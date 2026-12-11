"""Shared oversampled block: one up and down conversion for the nonlinear modules (ADR 0001).

This is the reference the C++ OversampledBlock (core/) is tested against.

Factor by base sample rate: 4x below 88.2 kHz, 2x below 176.4 kHz, 1x above.
The conversion is a cascade of 2x stages, each with a halfband filter whose
transition band is centred on a quarter of the stage's output rate:

  stage 1 (base to 2x):  passes up to 0.45 base fs and stops from 0.55 base fs,
                         so nothing above 0.55 fs can fold back below 0.45 fs;
  stage 2 (2x to 4x):    passes up to 0.45 and stops from 1.45 base fs
                         (0.1125 and 0.3625 of the 4x rate).

Two filter types:

  "linear"   Linear-phase FIR halfbands (Kaiser-windowed sinc). The total delay
             is padded at the top rate to a whole number of base-rate samples,
             which is the latency the plugin reports.
  "iir"      Polyphase allpass halfbands (elliptic, after Valenzuela and
             Constantinides, the design used by Laurent de Soras's hiir).
             Minimum phase with a few samples of frequency-dependent group
             delay; the plugin reports 0 latency in this mode (ADR 0002).

Both reach at least 120 dB of stopband attenuation.

Sample alignment, which the C++ code matches exactly:
  FIR up:    zero-stuff (input on even output samples), filter with 2 h.
  FIR down:  filter with h, keep the even samples.
  IIR up:    out[2n] = A(x)[n], out[2n+1] = B(x)[n].
  IIR down:  out[n] = (A(even)[n] + B(odd)[n-1]) / 2.
A and B are cascades of first-order allpass sections (c + z^-1)/(1 + c z^-1)
at the lower rate, using the even- and odd-indexed coefficients.
"""

from __future__ import annotations

import math

import numpy as np
from scipy.signal import lfilter

PASSBAND = 0.45          # of the base sample rate
STOPBAND = 0.55          # of the base sample rate (stage 1)
FIR_DESIGN_ATTENUATION_DB = 122.0   # Kaiser target; measured stopband >= 120 dB
IIR_ATTENUATION_DB = 120.0


def factor_for(sample_rate: float) -> int:
    if sample_rate < 88200.0:
        return 4
    if sample_rate < 176400.0:
        return 2
    return 1


def stage_transition(stage: int) -> float:
    """Half-width of the transition band around 0.25, in cycles per sample at the
    stage's output rate (stage 1 = base to 2x)."""
    if stage == 1:
        return (STOPBAND - PASSBAND) / 4.0      # 0.225 to 0.275 of the 2x rate
    # Later stages protect the passband from images of everything below 0.55 base fs.
    rate = 2 ** stage
    return 0.25 - PASSBAND / rate


# ---- FIR halfbands -------------------------------------------------------------------

def kaiser_beta(attenuation_db: float) -> float:
    return 0.1102 * (attenuation_db - 8.7)


def fir_halfband(transition: float, attenuation_db: float = FIR_DESIGN_ATTENUATION_DB) -> np.ndarray:
    """Kaiser-windowed halfband, unity DC gain, length 4k + 3 so the outermost taps are nonzero."""
    dw = 2.0 * math.pi * 2.0 * transition
    n = math.ceil((attenuation_db - 8.0) / (2.285 * dw)) + 1
    while n % 4 != 3:
        n += 1
    k = np.arange(n) - (n - 1) // 2
    return 0.5 * np.sinc(k / 2.0) * np.kaiser(n, kaiser_beta(attenuation_db))


# ---- IIR halfbands -------------------------------------------------------------------

def _transition_param(transition: float) -> tuple[float, float]:
    k = math.tan((1.0 - 2.0 * transition) * math.pi / 4.0) ** 2
    kk = (1.0 - k * k) ** 0.25
    e = 0.5 * (1.0 - kk) / (1.0 + kk)
    e4 = e ** 4
    q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)))
    return k, q


def _order(attenuation_db: float, q: float) -> int:
    a = 10.0 ** (-attenuation_db / 10.0)
    a = a / (1.0 - a)
    n = math.ceil(math.log(a * a / 16.0) / math.log(q))
    if n % 2 == 0:
        n += 1
    return max(n, 3)


def _coefficient(index: int, k: float, q: float, order: int) -> float:
    c = index + 1
    num, j, sign = 0.0, 0, 1.0
    while True:
        term = q ** (j * (j + 1)) * math.sin((2 * j + 1) * c * math.pi / order) * sign
        num += term
        sign, j = -sign, j + 1
        if abs(term) < 1e-100:
            break
    den, j, sign = 0.0, 1, -1.0
    while True:
        term = q ** (j * j) * math.cos(2 * j * c * math.pi / order) * sign
        den += term
        sign, j = -sign, j + 1
        if abs(term) < 1e-100:
            break
    ww = num * q ** 0.25 / (den + 0.5)
    w2 = ww * ww
    x = math.sqrt((1.0 - w2 * k) * (1.0 - w2 / k)) / (1.0 + w2)
    return (1.0 - x) / (1.0 + x)


def iir_halfband(transition: float, attenuation_db: float = IIR_ATTENUATION_DB) -> list[float]:
    k, q = _transition_param(transition)
    order = _order(attenuation_db, q)
    return [_coefficient(i, k, q, order) for i in range((order - 1) // 2)]


def _allpass_chain(coefs: list[float], x: np.ndarray) -> np.ndarray:
    for c in coefs:
        x = lfilter([c, 1.0], [1.0, c], x)
    return x


# ---- The block -----------------------------------------------------------------------

class Oversampler:
    """Up and down conversion of planar audio shaped (channels, frames)."""

    def __init__(self, sample_rate: float, mode: str = "linear", inner_latency: int = 0):
        """inner_latency: delay in oversampled samples added by the processing inside the
        block (for example the clipper's 3); linear mode pads so the total stays whole."""
        if mode not in ("linear", "iir"):
            raise ValueError("mode must be 'linear' or 'iir'")
        self.mode = mode
        self.factor = factor_for(sample_rate)
        self.stages = int(round(math.log2(self.factor)))
        self.fir = [fir_halfband(stage_transition(s + 1)) for s in range(self.stages)]
        self.iir = [iir_halfband(stage_transition(s + 1)) for s in range(self.stages)]

        # Delay at the top rate, padded to whole base-rate samples (linear mode only).
        delay = sum((len(h) - 1) * 2 ** (self.stages - s - 1) for s, h in enumerate(self.fir)) + inner_latency
        self.pad = (-delay) % self.factor if mode == "linear" else 0
        self.latency = (delay + self.pad) // self.factor if mode == "linear" else 0
        # Low-latency mode reports 0 but the inner delay still exists; at 1x it is whole samples.
        if mode == "iir" and self.factor == 1:
            self.latency = inner_latency

    def up(self, x: np.ndarray) -> np.ndarray:
        y = np.asarray(x, dtype=np.float64)
        for s in range(self.stages):
            y = np.stack([self._up_stage(ch, s) for ch in y])
        return y

    def down(self, y: np.ndarray) -> np.ndarray:
        y = np.asarray(y, dtype=np.float64)
        if self.pad:
            y = np.concatenate([np.zeros((y.shape[0], self.pad)), y[:, :y.shape[1] - self.pad]], axis=1)
        for s in reversed(range(self.stages)):
            y = np.stack([self._down_stage(ch, s) for ch in y])
        return y

    def _up_stage(self, x: np.ndarray, s: int) -> np.ndarray:
        out = np.zeros(2 * len(x))
        if self.mode == "linear":
            out[0::2] = x
            return lfilter(2.0 * self.fir[s], [1.0], out)
        c = self.iir[s]
        out[0::2] = _allpass_chain(c[0::2], x)
        out[1::2] = _allpass_chain(c[1::2], x)
        return out

    def _down_stage(self, y: np.ndarray, s: int) -> np.ndarray:
        if self.mode == "linear":
            return lfilter(self.fir[s], [1.0], y)[0::2]
        c = self.iir[s]
        a = _allpass_chain(c[0::2], y[0::2])
        b = _allpass_chain(c[1::2], y[1::2])
        b = np.concatenate([[0.0], b[:-1]])
        return 0.5 * (a + b)
