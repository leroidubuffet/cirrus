"""Loudness and true-peak meter, after ITU-R BS.1770-5 and EBU Tech 3341 and 3342.

This is the reference the C++ LoudnessMeter (core/) is tested against. It
favours clarity over speed and computes every statistic exactly; the C++ meter
uses histograms so it can run for any length of time without allocating, and
matches these values within a stated tolerance.

Timing. Audio is split into hops of 10 ms. After each complete hop j:
  momentary[j]  = loudness of the last 40 hops (400 ms), -inf before 40 hops,
  short_term[j] = loudness of the last 300 hops (3 s), -inf before 300 hops,
  psr[j]        = highest true peak in the last 300 hops minus short_term[j].
A trailing partial hop is ignored. Updating every 10 ms keeps a 400 ms burst
that starts between updates within 0.05 dB of its level, which Tech 3341
cases 13 and 14 require (100 ms updates can miss 40 ms of it, -0.46 dB).

Integrated loudness and loudness range use blocks every 100 ms (every 10th
hop, from 400 ms and 3 s): the 75 % overlap BS.1770 specifies for gating
blocks, and Tech 3342's 10 Hz. Integrated loudness gates the 400 ms blocks
at -70 LUFS absolute and -10 LU relative, keeping blocks strictly above each
gate (BS.1770-5). Loudness range gates the 3 s blocks at -70 LUFS and -20 LU,
keeping blocks at or above each gate, and takes the 95th minus the 10th
percentile by nearest rank, sorted[floor(p * (n - 1) + 0.5)], exactly as the
MATLAB code in Tech 3342 does.

True peak oversamples 4x at every sample rate with a Kaiser-windowed sinc (beta 8) of 48 taps per phase, whose
phases stay within 0.001 dB of unity gain up to 0.4 fs. The unfiltered
samples are included too, so true peak is never below sample peak. Like any
4x meter it can under-read content near Nyquist (BS.1770-5 Annex 2 gives a
worst case of 0.688 dB). BS.1770-5 allows less oversampling at higher rates,
but 2x at 96 kHz misses EBU Tech 3341 cases 21 and 23 by 0.15 dB, so Cirrus
keeps 4x everywhere.
"""

from __future__ import annotations

import math
from dataclasses import dataclass

import numpy as np
from scipy.signal import lfilter

ABSOLUTE_GATE_LUFS = -70.0
RELATIVE_GATE_LU = -10.0
LRA_RELATIVE_GATE_LU = -20.0
LRA_LOW_PERCENTILE = 0.10
LRA_HIGH_PERCENTILE = 0.95
HOP_SECONDS = 0.01
MOMENTARY_HOPS = 40
SHORT_TERM_HOPS = 300
BLOCK_STRIDE_HOPS = 10      # gating blocks (integrated, LRA) every 100 ms
TRUE_PEAK_TAPS_PER_PHASE = 48
TRUE_PEAK_KAISER_BETA = 8.0

# Analog prototypes whose bilinear transforms give the BS.1770 coefficients
# at 48 kHz to within 1e-15 (derivation as in libebur128).
SHELF_HZ = 1681.974450955533
SHELF_GAIN_DB = 3.999843853973347
SHELF_Q = 0.7071752369554196
SHELF_VB_EXPONENT = 0.4996667741545416
HIGHPASS_HZ = 38.13547087602444
HIGHPASS_Q = 0.5003270373238773


def k_weighting(sample_rate: float) -> tuple[tuple[list[float], list[float]], ...]:
    """(b, a) for the two K-weighting stages: the shelf, then the RLB high-pass."""
    k = math.tan(math.pi * SHELF_HZ / sample_rate)
    vh = 10.0 ** (SHELF_GAIN_DB / 20.0)
    vb = vh ** SHELF_VB_EXPONENT
    a0 = 1.0 + k / SHELF_Q + k * k
    shelf = ([(vh + vb * k / SHELF_Q + k * k) / a0,
              2.0 * (k * k - vh) / a0,
              (vh - vb * k / SHELF_Q + k * k) / a0],
             [1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / SHELF_Q + k * k) / a0])

    k = math.tan(math.pi * HIGHPASS_HZ / sample_rate)
    a0 = 1.0 + k / HIGHPASS_Q + k * k
    highpass = ([1.0, -2.0, 1.0],
                [1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / HIGHPASS_Q + k * k) / a0])
    return shelf, highpass


def oversampling_factor(sample_rate: float) -> int:
    """4x at every rate; see the module notes."""
    return 4


def true_peak_kernel(factor: int) -> np.ndarray:
    """Interpolation kernel, length taps_per_phase * factor + 1, centred on a sample."""
    length = TRUE_PEAK_TAPS_PER_PHASE * factor + 1
    n = np.arange(length, dtype=np.float64)
    centre = (length - 1) / 2.0
    window = np.kaiser(length, TRUE_PEAK_KAISER_BETA)
    return np.sinc((n - centre) / factor) * window


def energy_to_lufs(z: float) -> float:
    return -0.691 + 10.0 * math.log10(z) if z > 0.0 else -math.inf


def amplitude_to_db(a: float) -> float:
    return 20.0 * math.log10(a) if a > 0.0 else -math.inf


def nearest_rank(sorted_values: np.ndarray, p: float) -> float:
    return float(sorted_values[int(math.floor(p * (len(sorted_values) - 1) + 0.5))])


@dataclass
class Measurement:
    momentary: np.ndarray       # LUFS per hop
    short_term: np.ndarray      # LUFS per hop
    psr: np.ndarray             # dB per hop
    integrated: float           # LUFS
    loudness_range: float       # LU
    true_peak: float            # dBTP
    sample_peak: float          # dBFS
    plr: float                  # dB


def _true_peak_per_sample(x: np.ndarray, factor: int) -> np.ndarray:
    """Highest absolute interpolated value attributed to each input sample (causal)."""
    peak = np.abs(x)
    if factor == 1:
        return peak
    h = true_peak_kernel(factor)
    # Phase 0 is the input itself, delayed; |x| above already covers it.
    for phase in range(1, factor):
        peak = np.maximum(peak, np.abs(lfilter(h[phase::factor], [1.0], x)))
    return peak


def measure(audio: np.ndarray, sample_rate: int, weights: list[float] | None = None) -> Measurement:
    """Measure planar audio shaped (channels, frames)."""
    audio = np.asarray(audio, dtype=np.float64)
    channels, frames = audio.shape
    hop = round(sample_rate * HOP_SECONDS)
    if hop * 100 != sample_rate:
        raise ValueError("sample rate must be a multiple of 100 Hz")
    weights = [1.0] * channels if weights is None else list(weights)

    hops = frames // hop
    usable = hops * hop
    (b1, a1), (b2, a2) = k_weighting(sample_rate)
    factor = oversampling_factor(sample_rate)

    hop_energy = np.zeros(hops)                  # weighted sum over channels of sum of squares
    hop_peak = np.zeros(hops)                    # true peak, linear
    sample_peak = 0.0
    for c in range(channels):
        x = audio[c]
        y = lfilter(b2, a2, lfilter(b1, a1, x))
        hop_energy += weights[c] * np.sum((y[:usable] ** 2).reshape(hops, hop), axis=1)
        tp = _true_peak_per_sample(x, factor)
        if hops:
            hop_peak = np.maximum(hop_peak, np.max(tp[:usable].reshape(hops, hop), axis=1))
        if frames:
            sample_peak = max(sample_peak, float(np.max(np.abs(x[:usable]))) if usable else 0.0)

    def windowed(n_hops: int) -> np.ndarray:
        """Mean-square energy of the last n_hops at each hop, NaN before the window fills."""
        out = np.full(hops, np.nan)
        if hops >= n_hops:
            sums = np.convolve(hop_energy, np.ones(n_hops), mode="valid")
            out[n_hops - 1:] = sums / (n_hops * hop)
        return out

    def to_lufs(z: np.ndarray) -> np.ndarray:
        return np.array([energy_to_lufs(v) if not np.isnan(v) else -math.inf for v in z])

    m_energy = windowed(MOMENTARY_HOPS)
    s_energy = windowed(SHORT_TERM_HOPS)
    momentary = to_lufs(m_energy)
    short_term = to_lufs(s_energy)

    # Gating blocks every 100 ms: hops 9, 19, 29, ... once the window is full.
    on_stride = (np.arange(hops) + 1) % BLOCK_STRIDE_HOPS == 0

    # Integrated loudness over the 400 ms gating blocks.
    blocks = m_energy[on_stride & ~np.isnan(m_energy)]
    loud = np.array([energy_to_lufs(z) for z in blocks])
    above_abs = blocks[loud > ABSOLUTE_GATE_LUFS]
    integrated = -math.inf
    if above_abs.size:
        rel_gate = energy_to_lufs(float(np.mean(above_abs))) + RELATIVE_GATE_LU
        gated = blocks[(loud > ABSOLUTE_GATE_LUFS) & (loud > rel_gate)]
        if gated.size:
            integrated = energy_to_lufs(float(np.mean(gated)))

    # Loudness range over the 3 s blocks.
    st_blocks = s_energy[on_stride & ~np.isnan(s_energy)]
    st_loud = np.array([energy_to_lufs(z) for z in st_blocks])
    st_above_abs = st_blocks[st_loud >= ABSOLUTE_GATE_LUFS]
    lra = 0.0
    if st_above_abs.size:
        rel_gate = energy_to_lufs(float(np.mean(st_above_abs))) + LRA_RELATIVE_GATE_LU
        kept = np.sort(st_loud[(st_loud >= ABSOLUTE_GATE_LUFS) & (st_loud >= rel_gate)])
        if kept.size:
            lra = nearest_rank(kept, LRA_HIGH_PERCENTILE) - nearest_rank(kept, LRA_LOW_PERCENTILE)

    psr = np.full(hops, -math.inf)
    for j in range(SHORT_TERM_HOPS - 1, hops):
        if np.isfinite(short_term[j]):
            psr[j] = amplitude_to_db(float(np.max(hop_peak[j - SHORT_TERM_HOPS + 1:j + 1]))) - short_term[j]

    true_peak = amplitude_to_db(float(np.max(hop_peak))) if hops else -math.inf
    return Measurement(
        momentary=momentary,
        short_term=short_term,
        psr=psr,
        integrated=integrated,
        loudness_range=lra,
        true_peak=true_peak,
        sample_peak=amplitude_to_db(sample_peak),
        plr=true_peak - integrated if math.isfinite(integrated) else -math.inf,
    )
