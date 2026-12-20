"""Linkwitz-Riley crossovers and the multiband compressor (issue #34).

The reference for core::Crossover and core::MultibandCompressor.

Crossover. Each crossover at frequency f is a fourth-order Linkwitz-Riley
pair: low = LP(LP(x)), high = HP(HP(x)), with LP and HP the second-order
Butterworth sections of the RBJ cookbook (Q = 1/sqrt 2). low + high is the
second-order allpass AP at f with the same Q, exactly: the bilinear
transform keeps the analogue identity.

N bands use N - 1 crossovers f1 < f2 < ..., split from the bottom:

    rest = x
    band k = LP_k(LP_k(rest)), rest = HP_k(HP_k(rest))   for k = 1 ... N - 1
    band N = rest

and each band k < N then goes through AP_j for every crossover j above it,
in increasing order. Every band then carries the same phase, so the bands
sum to AP_1 AP_2 ... AP_(N-1) x: flat magnitude, and a phase that only the
linear-phase crossovers (a later pull request) avoid.

Multiband compressor. Each band goes through its own compressor
(compressor.compress, detecting on that band, channels linked), and the
bands are summed. With every band neutral the output is the allpassed input.

A frame with a non-finite sample is replaced by silence before the split,
since it would otherwise stay in the filters for good, and is output as 0.
"""

from __future__ import annotations

import math

import numpy as np
from scipy import signal

from . import compressor

Q = 1.0 / math.sqrt(2.0)
MAX_BANDS = 4


def biquad(kind: str, freq: float, sample_rate: float) -> tuple[float, float, float, float, float]:
    """RBJ cookbook second-order section, Q = 1/sqrt 2: b0, b1, b2, a1, a2 (a0 = 1)."""
    w = 2.0 * math.pi * freq / sample_rate
    cw, alpha = math.cos(w), math.sin(w) / (2.0 * Q)
    a0 = 1.0 + alpha
    a1, a2 = -2.0 * cw / a0, (1.0 - alpha) / a0
    if kind == "lowpass":
        b = ((1.0 - cw) / 2.0 / a0, (1.0 - cw) / a0, (1.0 - cw) / 2.0 / a0)
    elif kind == "highpass":
        b = ((1.0 + cw) / 2.0 / a0, -(1.0 + cw) / a0, (1.0 + cw) / 2.0 / a0)
    elif kind == "allpass":
        b = ((1.0 - alpha) / a0, -2.0 * cw / a0, (1.0 + alpha) / a0)
    else:
        raise ValueError(kind)
    return (*b, a1, a2)


def _run(coeffs, x):
    b0, b1, b2, a1, a2 = coeffs
    return signal.lfilter([b0, b1, b2], [1.0, a1, a2], x, axis=-1)


def split(x: np.ndarray, sample_rate: float, crossovers: list[float]) -> list[np.ndarray]:
    """Planar audio (channels, frames) into len(crossovers) + 1 bands, lowest first."""
    rest = np.asarray(x, dtype=np.float64)
    bands = []
    for f in crossovers:
        lp, hp = biquad("lowpass", f, sample_rate), biquad("highpass", f, sample_rate)
        bands.append(_run(lp, _run(lp, rest)))
        rest = _run(hp, _run(hp, rest))
    bands.append(rest)
    for k in range(len(crossovers)):
        for f in crossovers[k + 1:]:
            bands[k] = _run(biquad("allpass", f, sample_rate), bands[k])
    return bands


def allpass_chain(x: np.ndarray, sample_rate: float, crossovers: list[float]) -> np.ndarray:
    """What the bands sum to: x through every crossover's allpass."""
    y = np.asarray(x, dtype=np.float64)
    for f in crossovers:
        y = _run(biquad("allpass", f, sample_rate), y)
    return y


def compress(x: np.ndarray, sample_rate: float, crossovers: list[float],
             bands: list[dict]) -> tuple[np.ndarray, list[np.ndarray]]:
    """Multiband compression. bands holds one dict of compressor.compress keyword
    arguments per band. Returns (output, reduction in dB per band and frame)."""
    if len(bands) != len(crossovers) + 1:
        raise ValueError("need one band setting per band")
    x = np.asarray(x, dtype=np.float64)
    bad = ~np.all(np.isfinite(x), axis=0)
    parts = split(np.where(bad, 0.0, x), sample_rate, crossovers)
    out = np.zeros_like(parts[0])
    reductions = []
    for part, kw in zip(parts, bands):
        y, r = compressor.compress(part, sample_rate, **kw)
        out += y
        reductions.append(r)
    out[:, bad] = 0.0
    return out, reductions
