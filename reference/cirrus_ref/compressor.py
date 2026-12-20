"""Wideband compressor (issue #34). The reference for core::Compressor.

A feed-forward compressor with its gain computer and smoothing in the log
domain, after Giannoulis, Massberg and Reiss, "Digital Dynamic Range
Compressor Design: A Tutorial and Analysis", JAES 60(6), 2012. Cirrus adds a
slow detector for program-dependent release and an optional sidechain
high-pass filter.

Per frame n:

  1. Sidechain     each channel through the high-pass filter (if on).
  2. Level         peak mode (rms_ms = 0): l = 20 log10 of the largest |value|
                   over the channels. RMS mode: each channel's mean square m
                   follows v^2 through a one-pole of time constant rms_ms, and
                   l = 10 log10(2 m) of the largest m. The factor 2 (+3.01 dB)
                   makes a sine read its peak level in both modes. Either way
                   the channels are linked, so the image never shifts. l is
                   floored at FLOOR_DB.
  3. Gain computer the reduction the static curve asks for, in dB, with
                   threshold T, ratio R and knee W (the curve is l - t):
                       0                                     2 (l - T) < -W
                       (1 - 1/R) (l - T + W/2)^2 / (2 W)     |2 (l - T)| <= W
                       (1 - 1/R) (l - T)                     2 (l - T) > W
                   Written as a reduction, ratio 1 and levels under the knee
                   give exactly 0, so the output is the input bit for bit.
  4. Fast detector f follows t with the attack time while t > f and the
                   release time otherwise (a branching one-pole, in dB).
  5. Slow detector s does the same with SLOW_ATTACK_MS and RELEASE_RATIO
                   times the release.
  6. Reduction     r = max(f, adaptive s).
  7. Gain          g = 10^((makeup - r) / 20); out = x ((1 - mix) + mix g).

Why release adapts. A short peak barely charges the slow detector, so the
fast one alone sets the recovery. Sustained compression charges the slow one,
and after the peak the reduction then falls at its slower rate: less pumping
on dense material, fast recovery after isolated transients. adaptive = 0
turns the slow detector off.

Why RMS is the default. A peak detector at the base rate sees a sine's
largest sample drift as the sine slides past the sample grid, and turns that
into slow gain modulation: sidebands near -84 dB with the default settings,
where the 5 ms RMS detector gives -130 dB or lower (docs/compressor.md).

Detector values below TINY_DB, and mean squares below TINY_SQUARE, are set to
0, so a decaying detector never reaches subnormal numbers, which are slow on
some CPUs.

A frame with a non-finite sample is output as 0 and leaves the detectors
where they were. The compressor has no lookahead and no latency.
"""

from __future__ import annotations

import math

import numpy as np

FLOOR_DB = -200.0
SLOW_ATTACK_MS = 300.0
RELEASE_RATIO = 4.0
TINY_DB = 1e-9
TINY_SQUARE = 1e-30


def coefficient(ms: float, sample_rate: float) -> float:
    return math.exp(-1000.0 / (ms * sample_rate))


def reduction_db(level_db: float, threshold_db: float, ratio: float, knee_db: float) -> float:
    """What the static curve takes off a level, in dB (0 or more)."""
    over = level_db - threshold_db
    slope = 1.0 - 1.0 / ratio
    if 2.0 * over < -knee_db:
        return 0.0
    if knee_db > 0.0 and 2.0 * abs(over) <= knee_db:
        return slope * (over + knee_db / 2.0) ** 2 / (2.0 * knee_db)
    return slope * over


def highpass(cutoff_hz: float, sample_rate: float) -> tuple[float, float, float, float, float]:
    """Second-order Butterworth high-pass (RBJ cookbook, Q = 1/sqrt 2): b0, b1, b2, a1, a2."""
    w = 2.0 * math.pi * cutoff_hz / sample_rate
    cw, alpha = math.cos(w), math.sin(w) / (2.0 * (1.0 / math.sqrt(2.0)))
    a0 = 1.0 + alpha
    return ((1.0 + cw) / 2.0 / a0, -(1.0 + cw) / a0, (1.0 + cw) / 2.0 / a0, -2.0 * cw / a0, (1.0 - alpha) / a0)


def compress(x: np.ndarray, sample_rate: float, threshold_db: float = -18.0, ratio: float = 2.0,
             knee_db: float = 6.0, attack_ms: float = 30.0, release_ms: float = 200.0,
             adaptive: float = 1.0, makeup_db: float = 0.0, mix: float = 1.0,
             sidechain_hz: float = 0.0, rms_ms: float = 5.0) -> tuple[np.ndarray, np.ndarray]:
    """Compress planar audio (channels, frames). Returns (output, reduction in dB per frame)."""
    x = np.asarray(x, dtype=np.float64)
    channels, frames = x.shape
    att, rel = coefficient(attack_ms, sample_rate), coefficient(release_ms, sample_rate)
    slow_att = coefficient(SLOW_ATTACK_MS, sample_rate)
    slow_rel = coefficient(release_ms * RELEASE_RATIO, sample_rate)
    filtered = sidechain_hz > 0.0
    b0, b1, b2, a1, a2 = highpass(sidechain_hz, sample_rate) if filtered else (1.0, 0.0, 0.0, 0.0, 0.0)
    z = [[0.0, 0.0, 0.0, 0.0] for _ in range(channels)]  # x1, x2, y1, y2
    rms = rms_ms > 0.0
    avg = coefficient(rms_ms, sample_rate) if rms else 0.0
    m = [0.0] * channels

    out = np.empty_like(x)
    reduction = np.empty(frames)
    f = s = 0.0
    for n in range(frames):
        frame = x[:, n]
        if not np.all(np.isfinite(frame)):
            out[:, n] = 0.0
            reduction[n] = max(f, adaptive * s)
            continue
        peak = 0.0
        for ch in range(channels):
            v = frame[ch]
            if filtered:
                x1, x2, y1, y2 = z[ch]
                y = b0 * v + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
                z[ch] = [v, x1, y, y1]
                v = y
            if rms:
                m[ch] = avg * m[ch] + (1.0 - avg) * (v * v)
                m[ch] = 0.0 if m[ch] < TINY_SQUARE else m[ch]
                peak = max(peak, m[ch])
            else:
                peak = max(peak, abs(v))
        if peak <= 0.0:
            level = FLOOR_DB
        elif rms:
            level = max(FLOOR_DB, 10.0 * math.log10(2.0 * peak))
        else:
            level = max(FLOOR_DB, 20.0 * math.log10(peak))
        t = reduction_db(level, threshold_db, ratio, knee_db)
        f = att * f + (1.0 - att) * t if t > f else rel * f + (1.0 - rel) * t
        s = slow_att * s + (1.0 - slow_att) * t if t > s else slow_rel * s + (1.0 - slow_rel) * t
        f = 0.0 if f < TINY_DB else f
        s = 0.0 if s < TINY_DB else s
        r = max(f, adaptive * s)
        reduction[n] = r
        g = 10.0 ** ((makeup_db - r) / 20.0)
        out[:, n] = frame * ((1.0 - mix) + mix * g)
    return out, reduction
