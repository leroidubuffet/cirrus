"""Clipper with first-order antiderivative antialiasing (ADAA), run inside the
oversampled block (issue #18, ADR 0001). The reference for core::Clipper.

Shape. A ceiling c (linear) and a knee k in [0, 1]. With a = c (1 - k):
    |x| <= a              y = x
    a < |x| < a + 2 c k   y = sign(x) (|x| - (|x| - a)^2 / (4 c k))
    |x| >= a + 2 c k      y = sign(x) c
k = 0 is a hard clip. The knee is quadratic, so the curve and its slope are
continuous; it reaches the ceiling exactly at a + 2 c k with zero slope.

ADAA (Parker, Zavalishin and Le Bivic, DAFx 2016). With F the antiderivative
of the shape:
    y[n] = (F(x[n]) - F(x[n-1])) / (x[n] - x[n-1]),
falling back to f((x[n] + x[n-1]) / 2) when the two samples are within 1e-6.
y[n] is the average of the shape over the straight line between the samples,
so it cannot exceed the ceiling; a final clamp removes rounding of a few ulps.

Droop compensation. That average acts on everything, clipped or not, as the
filter (1 + z^-1) / 2: about -0.47 dB at 20 kHz at 192 kHz. A fixed 6-tap
linear-phase FIR before the shape cancels it to within 0.001 dB up to 20 kHz
at every oversampled rate Cirrus uses (176.4 kHz and up). It must come before
the shape: after it, its ringing would push peaks past the ceiling.

Latency: 2.5 samples (FIR) + 0.5 (ADAA) = 3 samples at the oversampled rate.
"""

from __future__ import annotations

import numpy as np
from scipy.signal import lfilter

ADAA_EPSILON = 1e-6
LATENCY_OVERSAMPLED = 3

# Least-squares fit of cos(w/2) * H(w) = 1 for f <= 0.12 of the oversampled rate; DC gain within 1e-9.
_HALF = (0.03744858822244519, -0.23638068418177016, 0.6989320963094838)
COMPENSATION = np.array(_HALF + _HALF[::-1])


class Shape:
    def __init__(self, ceiling: float, knee: float):
        if not 0.0 < ceiling:
            raise ValueError("ceiling must be positive")
        if not 0.0 <= knee <= 1.0:
            raise ValueError("knee must be in [0, 1]")
        self.c = ceiling
        self.k = knee
        self.a = ceiling * (1.0 - knee)
        self.b = self.a + 2.0 * ceiling * knee   # where the curve reaches the ceiling

    def f(self, x: np.ndarray) -> np.ndarray:
        ax = np.abs(x)
        y = np.where(ax <= self.a, ax, self.c)
        if self.k > 0.0:
            knee = (ax > self.a) & (ax < self.b)
            d = ax - self.a
            y = np.where(knee, ax - d * d / (4.0 * self.c * self.k), y)
        return np.sign(x) * y

    def F(self, x: np.ndarray) -> np.ndarray:
        """Antiderivative of f, even, with F(0) = 0."""
        ax = np.abs(x)
        a, b, c, k = self.a, self.b, self.c, self.k
        out = ax * ax / 2.0
        if k > 0.0:
            d = np.clip(ax - a, 0.0, 2.0 * c * k)
            knee_part = a * a / 2.0 + (np.minimum(ax, b) ** 2 - a * a) / 2.0 - d ** 3 / (12.0 * c * k)
            out = np.where(ax > a, knee_part, out)
        f_b = b * b / 2.0 - ((2.0 * c * k) ** 3 / (12.0 * c * k) if k > 0.0 else 0.0)
        return np.where(ax >= b, f_b + c * (ax - b), out)


def adaa(shape: Shape, x: np.ndarray, x_prev: float = 0.0) -> np.ndarray:
    prev = np.concatenate([[x_prev], x[:-1]])
    dx = x - prev
    near = np.abs(dx) < ADAA_EPSILON
    safe = np.where(near, 1.0, dx)
    y = (shape.F(x) - shape.F(prev)) / safe
    y = np.where(near, shape.f(0.5 * (x + prev)), y)
    return np.clip(y, -shape.c, shape.c)


def clip(x: np.ndarray, ceiling_db: float = -1.0, knee: float = 0.0, drive_db: float = 0.0) -> np.ndarray:
    """Clip planar audio (channels, frames) at the oversampled rate: drive, compensate, ADAA shape."""
    shape = Shape(10.0 ** (ceiling_db / 20.0), knee)
    gain = 10.0 ** (drive_db / 20.0)
    x = np.asarray(x, dtype=np.float64) * gain
    out = []
    for ch in x:
        pre = lfilter(COMPENSATION, [1.0], ch)
        out.append(adaa(shape, pre))
    return np.stack(out)
