"""Deterministic test signals.

Signals are computed in float64 and returned as float32 arrays shaped
(channels, frames), the planar layout the C++ tests use.
"""

import numpy as np


def db_to_gain(db: float) -> float:
    return float(10.0 ** (db / 20.0))


def sine(freq_hz: float, level_dbfs: float, sample_rate: int, seconds: float,
         channels: int = 2) -> np.ndarray:
    """A sine wave whose peak sits at level_dbfs, identical on every channel."""
    frames = round(seconds * sample_rate)
    t = np.arange(frames, dtype=np.float64) / sample_rate
    x = db_to_gain(level_dbfs) * np.sin(2.0 * np.pi * freq_hz * t)
    return np.tile(x, (channels, 1)).astype(np.float32)


def white_noise(rms_dbfs: float, sample_rate: int, seconds: float, seed: int,
                channels: int = 2) -> np.ndarray:
    """Gaussian white noise at rms_dbfs per channel, independent across channels."""
    frames = round(seconds * sample_rate)
    rng = np.random.Generator(np.random.PCG64(seed))
    x = rng.standard_normal((channels, frames))
    x *= db_to_gain(rms_dbfs) / np.sqrt(np.mean(x * x, axis=1, keepdims=True))
    return x.astype(np.float32)


# Bit-exact noise shared with the C++ tests (tests/support/TestSignals.h).
# Integer arithmetic and power-of-two scaling only, so both languages produce
# identical float32 samples on every platform.
LCG_A = 1664525
LCG_C = 1013904223
_MASK = 0xFFFFFFFF


def lcg_noise(frames: int, seed: int) -> np.ndarray:
    """Uniform noise in [-1, 1) from a 32-bit LCG; sample = ((s >> 8) - 2^23) / 2^23."""
    block = 4096
    mult = np.empty(block, dtype=np.uint64)
    add = np.empty(block, dtype=np.uint64)
    m, a = 1, 0
    for k in range(block):          # state after k+1 steps = mult[k] * s0 + add[k]
        m = (m * LCG_A) & _MASK
        a = (a * LCG_A + LCG_C) & _MASK
        mult[k], add[k] = m, a
    out = np.empty(frames, dtype=np.float32)
    state = seed & _MASK
    for start in range(0, frames, block):
        n = min(block, frames - start)
        states = (mult[:n] * np.uint64(state) + add[:n]) & np.uint64(_MASK)
        out[start:start + n] = ((states >> np.uint64(8)).astype(np.int64) - (1 << 23)).astype(np.float32) \
            * np.float32(2.0 ** -23)
        state = int(states[n - 1])
    return out


# Gain steps of the program signal, as powers of two so the scaling is exact.
PROGRAM_GAIN_EXPONENTS = (-1, -3, -4, -2, -7, -3, -1, -5, -13, -2)
PROGRAM_SEGMENT_SECONDS = 2


def program(sample_rate: int) -> np.ndarray:
    """20 s stereo test program: LCG noise (seeds 1 and 2) stepping through ten levels."""
    seg = PROGRAM_SEGMENT_SECONDS * sample_rate
    frames = seg * len(PROGRAM_GAIN_EXPONENTS)
    gains = np.repeat(np.array([2.0 ** e for e in PROGRAM_GAIN_EXPONENTS], dtype=np.float32), seg)
    return np.stack([lcg_noise(frames, 1) * gains, lcg_noise(frames, 2) * gains])
