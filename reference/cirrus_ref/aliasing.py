"""Aliasing measurement for nonlinear modules (issue #18).

A sine at a bin-centred frequency f0 goes through the processor; the output
spectrum (Kaiser window, beta 20, sidelobes below -150 dB) is searched from
20 Hz to 20 kHz for the strongest component that is not a harmonic of f0. A
harmonic folded back from above fs/2 lands between harmonics, so it is what
this measures. The result is in dB relative to the fundamental.
"""

from __future__ import annotations

from typing import Callable

import numpy as np
from scipy.signal.windows import kaiser

FRAMES = 1 << 16
SETTLE = 8192          # skipped at the start: filter start-up
EXCLUDE_BINS = 12      # around each harmonic: the window's main lobe


def bin_centred(freq: float, sample_rate: int, frames: int = FRAMES - SETTLE) -> float:
    return round(freq * frames / sample_rate) * sample_rate / frames


def worst_alias_db(y: np.ndarray, f0: float, sample_rate: int) -> float:
    w = kaiser(len(y), 20.0)
    spectrum = np.abs(np.fft.rfft(y * w))
    f = np.fft.rfftfreq(len(y), 1.0 / sample_rate)
    near = EXCLUDE_BINS * sample_rate / len(y)
    harmonic = f < 20.0
    for h in range(1, int(sample_rate / 2 / f0) + 1):
        harmonic |= np.abs(f - h * f0) <= near
    band = (f <= 20000.0) & ~harmonic
    return float(20.0 * np.log10(spectrum[band].max() / spectrum.max()))


def measure(process: Callable[[np.ndarray], np.ndarray], freq: float, amplitude: float,
            sample_rate: int = 48000) -> float:
    """process takes and returns planar (1, frames) audio at sample_rate."""
    f0 = bin_centred(freq, sample_rate)
    x = (amplitude * np.sin(2 * np.pi * f0 * np.arange(FRAMES) / sample_rate))[np.newaxis, :]
    return worst_alias_db(process(x)[0, SETTLE:], f0, sample_rate)
