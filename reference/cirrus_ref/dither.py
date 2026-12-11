"""Dither and word-length reduction (issue #21). The reference for core::Dither.

TPDF dither: the sum of two independent uniform values of +-0.5 LSB, so
triangular over +-1 LSB. Lipshitz, Wannamaker and Vanderkooy ("Quantization
and Dither: A Theoretical Survey", JAES 1992) show this makes the first and
second moments of the total error independent of the signal: no distortion
and no noise modulation, at a total error power of 1/4 LSB^2 (1/6 from the
dither, 1/12 from rounding).

Noise shaping by error feedback. With w[n] = x[n] - sum h_k e[n-k],
y[n] = Q(w[n] + d[n]) and e[n] = y[n] - w[n], the output is
y = x + e - sum h_k e[n-k]: the noise is filtered by 1 - sum h_k z^-k.

  44.1 and 48 kHz   The 5-tap "minimally audible" filter of Lipshitz,
                    Vanderkooy and Wannamaker (JAES 39(11), 1991): about
                    -16 dB below 3 kHz and a -27 dB dip near 4 kHz (at 44.1),
                    rising to +19 dB at 20 kHz.
  88.2 kHz and up   (1 - z^-1)^2: second order, the noise moved above the
                    audio band.

Rounding to the nearest step; the output is clamped to the format's range
after the error is taken, so a clipped sample cannot make the feedback run
away.

Random numbers: per channel, the 32-bit LCG of signals.py (A = 1664525,
C = 1013904223) seeded with 0x5EED + channel, two draws per sample, each
u = (s >> 8) / 2^24 - 0.5. C++ reproduces it bit for bit.

When dither applies: integer PCM output (16 or 24 bit). Float output keeps
everything; lossy encoders (AAC, Opus, Vorbis) take float input, so dither
would only add noise for them to code (Apple's AAC guidance says the same).
"""

from __future__ import annotations

import numpy as np

LIPSHITZ = (2.033, -2.165, 1.959, -1.590, 0.6149)
SECOND_ORDER = (2.0, -1.0)

LCG_A = 1664525
LCG_C = 1013904223
SEED = 0x5EED

FORMATS = {"pcm16": 16, "pcm24": 24, "float32": None, "aac": None, "opus": None, "vorbis": None}


def applies(fmt: str) -> bool:
    return FORMATS[fmt] is not None


def shaping_filter(sample_rate: float) -> tuple[float, ...]:
    return LIPSHITZ if sample_rate < 88200.0 else SECOND_ORDER


def _uniform_pairs(seed: int, frames: int) -> np.ndarray:
    s = seed & 0xFFFFFFFF
    out = np.empty(2 * frames)
    for i in range(2 * frames):
        s = (LCG_A * s + LCG_C) & 0xFFFFFFFF
        out[i] = (s >> 8) / 16777216.0 - 0.5
    return out.reshape(frames, 2)


def tpdf(seed: int, frames: int) -> np.ndarray:
    """Dither in LSB, triangular over (-1, 1)."""
    u = _uniform_pairs(seed, frames)
    return u[:, 0] + u[:, 1]


def reduce(x: np.ndarray, sample_rate: float, bits: int, shaped: bool = False,
           dither: bool = True) -> np.ndarray:
    """Quantize planar float audio to `bits`, returned as floats on that grid."""
    x = np.asarray(x, dtype=np.float64)
    scale = float(2 ** (bits - 1))
    lo, hi = -scale, scale - 1.0
    h = shaping_filter(sample_rate) if shaped else ()
    out = np.empty_like(x)
    for ch in range(x.shape[0]):
        d = tpdf(SEED + ch, x.shape[1]) if dither else np.zeros(x.shape[1])
        errors = [0.0] * len(h)
        for n in range(x.shape[1]):
            w = x[ch, n] * scale
            for k in range(len(h)):
                w -= h[k] * errors[k]
            q = np.floor(w + d[n] + 0.5)
            if h:
                errors = [q - w] + errors[:-1]
            out[ch, n] = min(max(q, lo), hi) / scale
    return out
