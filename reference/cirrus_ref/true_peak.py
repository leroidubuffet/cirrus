"""True-peak limiting (issue #20): interpolating peak detectors and the delivery
limiter that combines them. The reference for core::Limiter's true-peak
detection and core::TruePeakLimiter.

Two detectors, both "Nyquist" interpolators: kernels g with g[c] = 1 and
g[c + F k] = 0 for k != 0, so the input samples pass unchanged and only the
points between them are computed.

  In-block, 2x.   Inside the oversampled block (factor B), a halfband adds one
                  point between samples, for detection only: 8x the base rate
                  at 44.1 and 48 kHz, and 352.8 or 384 kHz at every rate. The
                  block's content stops at 0.55 base fs, so the halfband can be
                  short: transition half-width 0.25 - 0.1375 / B.
  Base rate, 8x.  The meter's own kernel (loudness.true_peak_kernel(8):
                  Kaiser sinc, beta 8, 48 taps per phase). Its even phases are
                  exactly the 4x meter's, so it reads at least as high as the
                  BS.1770 meter in Cirrus, on every signal.

Detector output for sample m: the largest of |x[m]| and the interpolated
points between m - 1 and m + 1, over all channels. It needs DELAY =
floor((F - 1 + c) / F) samples of future input; the limiter delays its audio
by the same amount.

The delivery limiter:
  1. up through the linear-phase oversampled block;
  2. the main two-stage limiter (limiter.py) at the oversampled rate, on the
     2x in-block detector; its latency is the block's inner latency;
  3. down;
  4. the measuring safety stage: the same limiter at the base rate, 1 ms
     lookahead, 10 ms release, no slow stage, on the 8x meter-kernel detector.
     It only acts where the down conversion moved a peak back over the
     ceiling, which happens with dense content near Nyquist. It aims
     SAFETY_MARGIN_DB under the ceiling.
"""

from __future__ import annotations

import numpy as np

from . import limiter, loudness, oversampling

SAFETY_LOOKAHEAD_MS = 1.0
SAFETY_RELEASE_MS = 10.0
# The safety stage's own gain ramp can lift an interpolated point by a few parts
# per million (measured at most 6.5e-6, 0.00006 dB); it aims this far under the
# ceiling so the output never reads above it.
SAFETY_MARGIN_DB = 0.002


def in_block_transition(block_factor: int) -> float:
    return 0.25 - 0.1375 / block_factor


def in_block_kernel(block_factor: int) -> np.ndarray:
    return 2.0 * oversampling.fir_halfband(in_block_transition(block_factor))


def meter_kernel() -> np.ndarray:
    return loudness.true_peak_kernel(8)


def delay(kernel: np.ndarray, factor: int) -> int:
    c = (len(kernel) - 1) // 2
    return (factor - 1 + c) // factor


def interpolated_peaks(x: np.ndarray, kernel: np.ndarray, factor: int) -> np.ndarray:
    """Linked peak per frame of planar x: |x[m]| and the points in (m - 1, m + 1).
    The signal is zero before frame 0 and after the last frame."""
    x = np.asarray(x, dtype=np.float64)
    c = (len(kernel) - 1) // 2
    frames = x.shape[1]
    out = np.zeros(frames)
    for ch in x:
        z = np.zeros((frames + 1) * factor)        # one zero frame first: segment (-1, 0)
        z[factor::factor] = ch
        v = np.convolve(z, kernel)[c:c + (frames + 1) * factor]
        seg = np.abs(v).reshape(frames + 1, factor)[:, 1:].max(axis=1)   # seg[k]: points in (k - 1, k)
        out = np.maximum(out, np.maximum(np.abs(ch), np.maximum(seg[:-1], seg[1:])))
    return out


def limit_with_detector(x: np.ndarray, sample_rate: float, kernel: np.ndarray, factor: int,
                        ceiling_db: float, lookahead_ms: float, release_ms: float, adaptive: float,
                        max_lookahead_ms: float) -> np.ndarray:
    """The limiter on an interpolating detector; latency = lookahead + detector delay."""
    peaks = interpolated_peaks(x, kernel, factor)
    y, _ = limiter.limit(x, sample_rate, ceiling_db, lookahead_ms, release_ms, adaptive,
                         max_lookahead_ms=max_lookahead_ms, detector=peaks)
    d = delay(kernel, factor)
    return np.concatenate([np.zeros((x.shape[0], d)), y], axis=1)[:, : x.shape[1]]


def main_latency(sample_rate: float, max_lookahead_ms: float = limiter.MAX_LOOKAHEAD_MS) -> int:
    """Latency of the main limiter in oversampled samples: the block's inner latency."""
    b = oversampling.factor_for(sample_rate)
    return limiter.lookahead_samples(max_lookahead_ms, sample_rate * b) + delay(in_block_kernel(b), 2)


def safety_latency(sample_rate: float) -> int:
    return limiter.lookahead_samples(SAFETY_LOOKAHEAD_MS, sample_rate) + delay(meter_kernel(), 8)


def latency(sample_rate: float, max_lookahead_ms: float = limiter.MAX_LOOKAHEAD_MS) -> int:
    block = oversampling.Oversampler(sample_rate, "linear", main_latency(sample_rate, max_lookahead_ms))
    return block.latency + safety_latency(sample_rate)


def limit(x: np.ndarray, sample_rate: float, ceiling_db: float = -1.0, lookahead_ms: float = 5.0,
          release_ms: float = 40.0, adaptive: float = 1.0,
          max_lookahead_ms: float = limiter.MAX_LOOKAHEAD_MS) -> np.ndarray:
    """The delivery limiter: a dBTP ceiling. Planar (channels, frames) in and out."""
    b = oversampling.factor_for(sample_rate)
    block = oversampling.Oversampler(sample_rate, "linear", main_latency(sample_rate, max_lookahead_ms))
    u = block.up(x)
    u = limit_with_detector(u, sample_rate * b, in_block_kernel(b), 2, ceiling_db, lookahead_ms,
                            release_ms, adaptive, max_lookahead_ms)
    y = block.down(u)
    return limit_with_detector(y, sample_rate, meter_kernel(), 8, ceiling_db - SAFETY_MARGIN_DB, SAFETY_LOOKAHEAD_MS,
                               SAFETY_RELEASE_MS, 0.0, SAFETY_LOOKAHEAD_MS)
