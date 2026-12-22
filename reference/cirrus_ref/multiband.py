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
linear-phase crossovers avoid.

Linear-phase crossovers (the Linear phase mode, ADR 0002). Each crossover
is a symmetric FIR h_k of 2D + 1 taps whose response is |LP_k|^2 with zero
phase: the magnitude of the LR4 low-pass. It is the autocorrelation of the
Butterworth section's impulse response g, which the section itself computes
in O(D) when run over g reversed; it is then cut to 2D + 1 taps and scaled
to a DC gain of exactly 1. The complement d - h_k, with d the impulse
delayed by D, has the response 1 - |LP_k|^2 = |HP_k|^2, the magnitude of
the LR4 high-pass, because the Butterworth pair is power complementary. So

    band 1 = h_1 x,  band k = (h_k - h_(k-1)) x,  band N = d x - h_(N-1) x

and the bands sum to x delayed by D, exactly. The C++ class runs the FIRs
as uniformly partitioned FFT convolutions in blocks of P samples and spreads
each block's work over the next block's callbacks, which adds 2P: the
latency is D + 2P (linear_latency).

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


def linear_layout(sample_rate: float) -> tuple[int, int]:
    """(D, P): the linear-phase FIR half length and the convolution block, scaled with
    the rate so the latency is about the same at every rate."""
    scale = 1 if sample_rate <= 50000 else 2 if sample_rate <= 100000 else 4
    return 4096 * scale, 512 * scale


def linear_latency(sample_rate: float) -> int:
    """D + 2P: the FIR centre, one block to collect and one to compute (issue #92)."""
    d, p = linear_layout(sample_rate)
    return d + 2 * p


def linear_kernel(freq: float, sample_rate: float, half_length: int) -> np.ndarray:
    """The 2D + 1 tap zero-phase LR4 low-pass, centred on tap D."""
    b0, b1, b2, a1, a2 = biquad("lowpass", freq, sample_rate)
    impulse = np.zeros(2 * half_length + 1)
    impulse[0] = 1.0
    g = signal.lfilter([b0, b1, b2], [1.0, a1, a2], impulse)
    # half[n] = sum over m of g[m] g[m + n]: the section run over g reversed, read backwards.
    half = signal.lfilter([b0, b1, b2], [1.0, a1, a2], g[::-1])[::-1][: half_length + 1]
    h = np.concatenate([half[:0:-1], half])
    return h / np.sum(h)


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


def split_linear(x: np.ndarray, sample_rate: float, crossovers: list[float]) -> list[np.ndarray]:
    """Linear-phase bands, each delayed by D (not P), lowest first."""
    x = np.asarray(x, dtype=np.float64)
    d, _ = linear_layout(sample_rate)
    frames = x.shape[1]
    delayed = np.concatenate([np.zeros((x.shape[0], d)), x], axis=1)[:, :frames]
    lows = [signal.convolve(x, linear_kernel(f, sample_rate, d)[np.newaxis, :], method="fft")[:, :frames]
            for f in crossovers]
    edges = [np.zeros_like(x), *lows, delayed]
    return [edges[k + 1] - edges[k] for k in range(len(crossovers) + 1)]


def allpass_chain(x: np.ndarray, sample_rate: float, crossovers: list[float]) -> np.ndarray:
    """What the bands sum to: x through every crossover's allpass."""
    y = np.asarray(x, dtype=np.float64)
    for f in crossovers:
        y = _run(biquad("allpass", f, sample_rate), y)
    return y


def compress(x: np.ndarray, sample_rate: float, crossovers: list[float],
             bands: list[dict], phase: str = "minimum") -> tuple[np.ndarray, list[np.ndarray]]:
    """Multiband compression. bands holds one dict of compressor.compress keyword
    arguments per band; phase is "minimum" (LR4) or "linear". Returns (output,
    reduction in dB per band and frame). Linear output is delayed by D + 2P."""
    if len(bands) != len(crossovers) + 1:
        raise ValueError("need one band setting per band")
    x = np.asarray(x, dtype=np.float64)
    bad = ~np.all(np.isfinite(x), axis=0)
    clean = np.where(bad, 0.0, x)
    if phase == "linear":
        d, p = linear_layout(sample_rate)
        frames = x.shape[1]
        clean = np.concatenate([np.zeros((x.shape[0], 2 * p)), clean], axis=1)[:, :frames]
        bad = np.concatenate([np.zeros(d + 2 * p, dtype=bool), bad])[:frames]
        parts = split_linear(clean, sample_rate, crossovers)
    elif phase == "minimum":
        parts = split(clean, sample_rate, crossovers)
    else:
        raise ValueError(phase)
    out = np.zeros_like(parts[0])
    reductions = []
    for part, kw in zip(parts, bands):
        y, r = compressor.compress(part, sample_rate, **kw)
        out += y
        reductions.append(r)
    out[:, bad] = 0.0
    return out, reductions
