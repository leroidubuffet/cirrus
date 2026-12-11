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
