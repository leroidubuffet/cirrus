"""Parametric EQ with matched second-order filters (issue #32). The reference for core::Equalizer.

Matched filters. Bells, low-pass and high-pass bands are second-order
sections designed after Martin Vicanek, "Matched Second Order Digital
Filters" (2016). The bilinear
transform squeezes the whole analogue frequency axis below Nyquist, so a bell
or shelf near 20 kHz at 44.1 kHz comes out narrower and lower than asked
for ("cramping"). Instead:

  1. Poles: the analogue prototype's poles mapped by impulse invariance,
     z = e^(s T), which keeps their frequency and damping exactly.
  2. Zeros: with phi = sin^2(w / 2), the squared magnitude of any section is
     B0 (1 - phi) + B1 phi + B2 4 phi (1 - phi), and the same for the
     denominator with A0, A1, A2 from the poles. B0, B1 and B2 are solved so
     that the digital magnitude equals the analogue one at DC, at Nyquist,
     and at the centre frequency (at fs / 4 for centres above it, where
     the match would be ill-conditioned). The numerator coefficients follow
     from B0, B1, B2 in closed form, minimum phase. The high-pass keeps its
     double zero at DC, g (1 - z^-1)^2, and matches g at the centre. Where a
     second-order section cannot meet all three points (big boosts with high
     Q near Nyquist) the centre match is given up and DC and Nyquist stay
     exact.
  3. Cuts: a bell cut is the exact reciprocal of the boost of the same size,
     so it is the matched boost inverted. That keeps a deep cut's notch,
     which matching the cut directly cannot place.

Shelves use the RBJ cookbook's bilinear design, prewarped at the centre.
Matching cannot follow a shelf whose numerator resonates or whose poles sit
past Nyquist (strong shelves high up), and gave errors of tens of dB there;
the bilinear shelf is always stable, reaches its full gain at Nyquist, and
only its transition is compressed near Nyquist (docs/eq.md).

The analogue prototypes are those of the RBJ cookbook, s normalised to the
centre frequency and A = 10^(gain / 40):

    bell        (s^2 + s A / Q + 1) / (s^2 + s / (A Q) + 1)
    low shelf   A (s^2 + s sqrt(A) / Q + A) / (A s^2 + s sqrt(A) / Q + 1)
    high shelf  A (A s^2 + s sqrt(A) / Q + 1) / (s^2 + s sqrt(A) / Q + A)
    low-pass    1 / (s^2 + s / Q + 1)
    high-pass   s^2 / (s^2 + s / Q + 1)

Placement. Each band filters both channels (stereo), one of them (left or
right), or the mid or side: m = (l + r) / 2, s = (l - r) / 2, the band
filters m or s, and l = m + s, r = m - s. Bands run in order.

Neutral bands. A disabled band, or a bell or shelf at 0 dB, is skipped, so a
neutral EQ returns its input bit for bit.

A frame with a non-finite sample is replaced by silence, since it would
otherwise stay in the filters for good, and is output as 0.
"""

from __future__ import annotations

import math

import numpy as np
from scipy import signal

from . import multiband

KINDS = ("bell", "low_shelf", "high_shelf", "low_pass", "high_pass")
PLACEMENTS = ("stereo", "left", "right", "mid", "side")
GAIN_KINDS = ("bell", "low_shelf", "high_shelf")
MAX_POLE_W = 0.9 * math.pi  # impulse invariance would wrap pole frequencies past Nyquist


def analog(kind: str, s: complex, a: float, q: float) -> complex:
    """The analogue prototype at s (normalised to the centre frequency)."""
    if kind == "bell":
        return (s * s + s * a / q + 1.0) / (s * s + s / (a * q) + 1.0)
    if kind == "low_shelf":
        r = math.sqrt(a)
        return a * (s * s + s * r / q + a) / (a * s * s + s * r / q + 1.0)
    if kind == "high_shelf":
        r = math.sqrt(a)
        return a * (a * s * s + s * r / q + 1.0) / (s * s + s * r / q + a)
    if kind == "low_pass":
        return 1.0 / (s * s + s / q + 1.0)
    if kind == "high_pass":
        return s * s / (s * s + s / q + 1.0)
    raise ValueError(kind)


def shelf(kind: str, freq: float, gain_db: float, q: float,
          sample_rate: float) -> tuple[float, float, float, float, float]:
    """RBJ cookbook shelf, bilinear with the centre prewarped: b0, b1, b2, a1, a2."""
    a = 10.0 ** (gain_db / 40.0)
    w = 2.0 * math.pi * freq / sample_rate
    c = math.cos(w)
    r = 2.0 * math.sqrt(a) * math.sin(w) / (2.0 * q)
    if kind == "low_shelf":
        b = (a * ((a + 1.0) - (a - 1.0) * c + r), 2.0 * a * ((a - 1.0) - (a + 1.0) * c),
             a * ((a + 1.0) - (a - 1.0) * c - r))
        d = ((a + 1.0) + (a - 1.0) * c + r, -2.0 * ((a - 1.0) + (a + 1.0) * c), (a + 1.0) + (a - 1.0) * c - r)
    else:
        b = (a * ((a + 1.0) + (a - 1.0) * c + r), -2.0 * a * ((a - 1.0) + (a + 1.0) * c),
             a * ((a + 1.0) + (a - 1.0) * c - r))
        d = ((a + 1.0) - (a - 1.0) * c + r, 2.0 * ((a - 1.0) - (a + 1.0) * c), (a + 1.0) - (a - 1.0) * c - r)
    return b[0] / d[0], b[1] / d[0], b[2] / d[0], d[1] / d[0], d[2] / d[0]


def design(kind: str, freq: float, gain_db: float, q: float,
           sample_rate: float) -> tuple[float, float, float, float, float]:
    """Second-order section: b0, b1, b2, a1, a2 (a0 = 1). Matched for bells and pass
    filters; shelves use shelf()."""
    if kind in ("low_shelf", "high_shelf"):
        return shelf(kind, freq, gain_db, q, sample_rate)
    if kind == "bell" and gain_db < 0.0:
        # A cut is the reciprocal of the boost of the same size, in these prototypes exactly.
        # Matching the boost and inverting it keeps a deep cut's notch, which matching the cut
        # directly cannot place; the boost's zeros are inside the unit circle, so it inverts.
        b0, b1, b2, a1, a2 = design(kind, freq, -gain_db, q, sample_rate)
        return 1.0 / b0, a1 / b0, a2 / b0, b1 / b0, b2 / b0
    a = 10.0 ** (gain_db / 40.0)
    w0 = 2.0 * math.pi * freq / sample_rate
    qp = a * q if kind == "bell" else q  # the denominator's Q; its frequency is the centre
    wp = min(w0, MAX_POLE_W)
    zeta = 1.0 / (2.0 * qp)
    if zeta <= 1.0:
        a1 = -2.0 * math.exp(-zeta * wp) * math.cos(math.sqrt(1.0 - zeta * zeta) * wp)
    else:
        a1 = -2.0 * math.exp(-zeta * wp) * math.cosh(math.sqrt(zeta * zeta - 1.0) * wp)
    a2 = math.exp(-2.0 * zeta * wp)

    def target(w):  # |H|^2 of the prototype at digital frequency w
        return abs(analog(kind, complex(0.0, w / w0), a, q)) ** 2

    big_a0, big_a1, big_a2 = (1.0 + a1 + a2) ** 2, (1.0 - a1 + a2) ** 2, -4.0 * a2

    if kind == "high_pass":
        # Keep the double zero at DC, g (1 - z^-1)^2, and match the magnitude at the centre.
        p1 = math.sin(w0 / 2.0) ** 2
        p0 = 1.0 - p1
        den = math.sqrt(big_a0 * p0 + big_a1 * p1 + big_a2 * 4.0 * p0 * p1)
        g = math.sqrt(target(w0)) * den / (4.0 * p1)
        return g, -2.0 * g, g, a1, a2
    big_b0 = target(0.0) * big_a0
    big_b1 = target(math.pi) * big_a1
    wm = min(w0, math.pi / 2.0)
    p1 = math.sin(wm / 2.0) ** 2
    p0 = 1.0 - p1
    p2 = 4.0 * p0 * p1
    big_b2 = (target(wm) * (big_a0 * p0 + big_a1 * p1 + big_a2 * p2) - big_b0 * p0 - big_b1 * p1) / p2

    r0, r1 = math.sqrt(big_b0), math.sqrt(big_b1)
    w = (r0 + r1) / 2.0
    # Past what a second-order section can do (big gains or high Q near Nyquist) the centre
    # match is given up: B2 is held at the edge, and DC and Nyquist stay exact.
    big_b2 = max(big_b2, -w * w)
    b0 = (w + math.sqrt(w * w + big_b2)) / 2.0
    b1 = (r0 - r1) / 2.0
    b2 = -big_b2 / (4.0 * b0)
    return b0, b1, b2, a1, a2


def response_db(coeffs, freqs, sample_rate):
    b0, b1, b2, a1, a2 = coeffs
    _, h = signal.freqz([b0, b1, b2], [1.0, a1, a2], worN=np.asarray(freqs, dtype=np.float64), fs=sample_rate)
    return 20.0 * np.log10(np.abs(h))


def analog_db(kind, freq, gain_db, q, freqs):
    a = 10.0 ** (gain_db / 40.0)
    return np.array([20.0 * math.log10(abs(analog(kind, complex(0.0, f / freq), a, q))) for f in freqs])


def neutral(band: dict) -> bool:
    return not band.get("enabled", True) or (band["kind"] in GAIN_KINDS and band.get("gain_db", 0.0) == 0.0)


def equalize(x: np.ndarray, sample_rate: float, bands: list[dict]) -> np.ndarray:
    """Planar audio (channels, frames) through the bands in order. A band is a dict with
    kind, freq, gain_db (gain kinds), q, placement (default stereo), enabled (default True)."""
    y = np.array(x, dtype=np.float64)
    channels = y.shape[0]
    bad = ~np.all(np.isfinite(y), axis=0)
    y[:, bad] = 0.0
    for band in bands:
        if neutral(band):
            continue
        b0, b1, b2, a1, a2 = design(band["kind"], band["freq"], band.get("gain_db", 0.0), band["q"], sample_rate)

        def run(v):
            return signal.lfilter([b0, b1, b2], [1.0, a1, a2], v)

        place = band.get("placement", "stereo")
        if place == "stereo":
            y = run(y)
        elif place == "left":
            y[0] = run(y[0])
        elif place == "right":
            if channels > 1:
                y[1] = run(y[1])
        elif channels == 1:
            if place == "mid":
                y[0] = run(y[0])
        else:
            m, s = (y[0] + y[1]) * 0.5, (y[0] - y[1]) * 0.5
            if place == "mid":
                m = run(m)
            else:
                s = run(s)
            y[0], y[1] = m + s, m - s
    y[:, bad] = 0.0
    return y


# Linear phase ---------------------------------------------------------------------------
#
# In linear phase each band keeps its section's magnitude, |H(e^jw)| from design(), and
# loses its phase, so switching the phase mode changes only the phase. Per frequency, a
# band is a real 2 x 2 matrix on (left, right):
#
#     stereo  [[H, 0], [0, H]]      left  [[H, 0], [0, 1]]      right  [[1, 0], [0, H]]
#     mid     [[(H + 1) / 2, (H - 1) / 2], [(H - 1) / 2, (H + 1) / 2]]
#     side    [[(1 + H) / 2, (1 - H) / 2], [(1 - H) / 2, (1 + H) / 2]]
#
# and the EQ is their product in band order, A = B_n ... B_1. Each entry of A becomes a
# zero-phase FIR of 2D + 1 taps: A sampled at 2D + 1 bins from DC to Nyquist, an inverse
# FFT of 4D points, cut to the taps around the centre. Cutting without a window is the
# least-squares best FIR of that length; a window only widened the error (docs/eq.md).
# With one channel, A is the scalar product of H over the stereo, left and mid bands.
#
# An entry that no band touches is exactly 1 on the diagonal or 0 off it; those are not
# filtered but copied or skipped, so a neutral EQ is the input delayed, bit for bit. The
# FIRs run as partitioned FFT convolutions in blocks of P, like the linear-phase
# crossovers, and the latency is D + 2P (multiband.linear_latency), whatever the settings.


def magnitude(coeffs, w: np.ndarray) -> np.ndarray:
    """|H(e^jw)| of a section, in the phi = sin^2(w / 2) form used by design(). In the cos w
    form the high-pass's double zero at DC came out of cancellation, and the square root
    made its rounding (1e-16) into errors of 1e-8 near DC; here B0 = (b0 + b1 + b2)^2 is
    exactly 0 for it."""
    b0, b1, b2, a1, a2 = coeffs
    phi = np.sin(w / 2.0) ** 2
    num = (b0 + b1 + b2) ** 2 * (1.0 - phi) + (b0 - b1 + b2) ** 2 * phi - 16.0 * b0 * b2 * phi * (1.0 - phi)
    den = (1.0 + a1 + a2) ** 2 * (1.0 - phi) + (1.0 - a1 + a2) ** 2 * phi - 16.0 * a2 * phi * (1.0 - phi)
    return np.sqrt(np.maximum(num / den, 0.0))  # rounding can take a zero just below 0


def linear_response(bands: list[dict], sample_rate: float, w: np.ndarray, channels: int):
    """A as entries [[a11, a12], [a21, a22]] (None for an exact 1 or 0), or [[a11]] for mono."""
    n = 2 if channels > 1 else 1
    a = [[None] * n for _ in range(n)]  # None: untouched (identity on the diagonal, 0 off it)

    def entry(i, j):
        return a[i][j] if a[i][j] is not None else np.full(len(w), 1.0 if i == j else 0.0)

    for band in bands:
        if neutral(band):
            continue
        h = magnitude(design(band["kind"], band["freq"], band.get("gain_db", 0.0), band["q"], sample_rate), w)
        place = band.get("placement", "stereo")
        if n == 1:
            if place in ("stereo", "left", "mid"):
                a[0][0] = h * entry(0, 0)
            continue
        if place in ("stereo", "left", "right"):
            gains = {"stereo": (h, h), "left": (h, None), "right": (None, h)}[place]
            for i, g in enumerate(gains):
                if g is not None:
                    for j in range(2):
                        if a[i][j] is not None or i == j:
                            a[i][j] = g * entry(i, j)
            continue
        p, q = ((h + 1.0) / 2.0, (h - 1.0) / 2.0) if place == "mid" else ((1.0 + h) / 2.0, (1.0 - h) / 2.0)
        e = [[entry(i, j) for j in range(2)] for i in range(2)]
        a = [[p * e[0][j] + q * e[1][j] for j in range(2)], [q * e[0][j] + p * e[1][j] for j in range(2)]]
    return a


def linear_kernels(bands: list[dict], sample_rate: float, channels: int):
    """The FIRs, 2D + 1 taps centred on tap D, per entry of A (None: copy or skip)."""
    d, _ = multiband.linear_layout(sample_rate)
    w = np.linspace(0.0, math.pi, 2 * d + 1)
    a = linear_response(bands, sample_rate, w, channels)

    def fir(spectrum):
        if spectrum is None:
            return None
        h = np.fft.irfft(spectrum, 4 * d)
        return np.concatenate([h[-d:], h[:d + 1]])

    return [[fir(e) for e in row] for row in a]


def equalize_linear(x: np.ndarray, sample_rate: float, bands: list[dict]) -> np.ndarray:
    """As equalize, in linear phase: the output is delayed by D + 2P."""
    d, p = multiband.linear_layout(sample_rate)
    latency = multiband.linear_latency(sample_rate)
    x = np.array(x, dtype=np.float64)
    channels, frames = x.shape
    bad = ~np.all(np.isfinite(x), axis=0)
    x[:, bad] = 0.0
    kernels = linear_kernels(bands, sample_rate, channels)
    n = len(kernels)
    y = np.zeros_like(x)
    for i in range(min(n, channels)):
        for j in range(n):
            k = kernels[i][j]
            if k is None:
                if i == j:  # the input delayed by d, the FIR's centre
                    y[i, d:] += x[j, :frames - d]
                continue
            y[i] += signal.fftconvolve(x[j], k)[:frames]
    out = np.zeros_like(y)
    out[:, 2 * p:] = y[:, :frames - 2 * p]
    out[:, np.concatenate([np.zeros(latency, dtype=bool), bad[:frames - latency]])] = 0.0
    return out
