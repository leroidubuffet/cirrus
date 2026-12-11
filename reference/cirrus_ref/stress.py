"""Stress signals for true-peak limiting (issues #20 and #28).

Each is 1 s, stereo, driven well over a -1 dBTP ceiling, faded in and out
over 10 ms (an abrupt edge is itself a full-band event no meter agrees on)
and followed by 2048 samples of silence so the limiter's output is flushed.
"""

from __future__ import annotations

from typing import Callable

import numpy as np

from . import signals

FADE_SECONDS = 0.01
TAIL = 2048


def _framed(x: np.ndarray, rate: int) -> np.ndarray:
    n = int(FADE_SECONDS * rate)
    w = np.ones(x.shape[1])
    ramp = 0.5 - 0.5 * np.cos(np.pi * np.arange(n) / n)
    w[:n], w[-n:] = ramp, ramp[::-1]
    return np.concatenate([x * w, np.zeros((x.shape[0], TAIL))], axis=1)


def _stereo(x: np.ndarray) -> np.ndarray:
    return np.stack([x, x])


def _sine(freq: float) -> Callable[[int], np.ndarray]:
    return lambda rate: _stereo(2.0 * np.sin(2 * np.pi * freq * np.arange(rate) / rate + 0.3))


def _square(freq: float) -> Callable[[int], np.ndarray]:
    return lambda rate: _stereo(2.0 * np.sign(np.sin(2 * np.pi * freq * np.arange(rate) / rate + 0.1) + 1e-12))


def _quarter_rate(rate: int) -> np.ndarray:
    return _stereo(2.0 * np.resize([1.0, 1.0, -1.0, -1.0], rate))   # true peak 3 dB over the samples


def _clipped_noise(rate: int) -> np.ndarray:
    rng = np.random.default_rng(1)
    return np.clip(rng.normal(0.0, 1.0, (2, rate)), -0.5, 0.5) * 4.0


def _program(rate: int) -> np.ndarray:
    return signals.program(rate)[:, :rate].astype(np.float64) * 8.0


def _impulses(rate: int) -> np.ndarray:
    x = np.zeros((2, rate))
    x[:, 997::4801] = 4.0
    x[1, 1499::3001] = -4.0
    return x


def _chirp(rate: int) -> np.ndarray:
    t = np.arange(rate) / rate
    top = 0.497 * rate
    return _stereo(3.0 * np.sin(2 * np.pi * (20.0 * t + (top - 20.0) / 2.0 * t * t)))


def _hf_bursts(rate: int) -> np.ndarray:
    x = np.zeros((2, rate))
    for k in range(10):
        start = k * rate // 10 + int(np.random.default_rng(k).integers(0, 100))
        n = np.arange(int(rate * 0.004))
        x[:, start:start + len(n)] = 3.0 * np.sin(2 * np.pi * (19000.0 + 200.0 * k) * n / rate + k)
    return x


def _white(rate: int) -> np.ndarray:
    return np.random.default_rng(9).normal(0.0, 4.0, (2, rate))


SIGNALS: dict[str, Callable[[int], np.ndarray]] = {
    "sine 997 Hz": _sine(997.0),
    "sine 10 kHz": _sine(10000.0),
    "sine 19 kHz": _sine(19000.0),
    "sine 20 kHz": _sine(20000.0),
    "sine 21.5 kHz": _sine(21500.0),
    "quarter-rate pattern": _quarter_rate,
    "square 1 kHz": _square(1000.0),
    "square 7 kHz": _square(7000.0),
    "clipped noise": _clipped_noise,
    "program x8": _program,
    "impulses": _impulses,
    "chirp to 0.497 fs": _chirp,
    "HF tone bursts": _hf_bursts,
    "white noise, 12 dB RMS": _white,
}


def make(name: str, rate: int) -> np.ndarray:
    return _framed(SIGNALS[name](rate), rate)
