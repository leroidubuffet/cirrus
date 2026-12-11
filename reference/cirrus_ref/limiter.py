"""Two-stage lookahead limiter (issue #19). The reference for core::Limiter.

The design follows Geraint Luff's Signalsmith article "Designing a
straightforward limiter" (2022): a per-sample required gain, a sliding minimum
over the lookahead, release, then cascaded box smoothing no longer than the
hold, with the audio delayed so the gain is already down when a peak arrives.
Cirrus adds a slow stage that gives program-dependent (adaptive) release.

Per sample n, with ceiling c and lookahead L samples:

  1. Required gain   r[n] = min(1, c / max over channels |x[n]|); 0 if not finite
                     (and a non-finite sample itself is output as 0).
  2. Hold            h[n] = min(r[n - L] ... r[n]).
  3. Slow stage      target = 1 - adaptive (1 - h[n]); s follows it, one-pole,
                     SLOW_ATTACK_MS down and SLOW_RELEASE_MS up.
  4. Fast stage      f = min(1, h[n] / s); e drops to f at once and recovers
                     toward it with the release time.
  5. Smoothing       p = s e through two box filters of lengths B1 + B2 = L + 2.
  6. Guarantee       g[n] = min(smoothed, r[n - L]).

Why the ceiling holds. s e <= h (step 4), each h covers r[n - L] for every
sample that the boxes average (steps 2 and 5), and an average of values that
are all <= r[n - L] is <= r[n - L]. Step 6 only removes rounding.

Why release adapts. A short overload is handled by the fast stage, which
recovers with the release time. Sustained overload pulls the slow stage down,
and the fast stage's requirement h / s relaxes, so recovery follows the slow
release instead: less pumping on dense material, fast recovery after
isolated transients. adaptive = 0 turns the slow stage off.

Latency. The audio is delayed by D samples, the largest lookahead prepared
for (5 ms by default), whatever the lookahead setting; g is delayed by D - L to
match. So changing the lookahead never changes the reported latency
(ADR 0002). With D = 0 the limiter has no lookahead and no latency.
"""

from __future__ import annotations

import math

import numpy as np

SLOW_ATTACK_MS = 400.0    # long enough that an isolated transient barely moves it
SLOW_RELEASE_MS = 500.0
MAX_LOOKAHEAD_MS = 5.0


def lookahead_samples(ms: float, sample_rate: float) -> int:
    return int(math.floor(ms * sample_rate / 1000.0 + 0.5))


def box_lengths(lookahead: int) -> tuple[int, int]:
    b1 = (lookahead + 3) // 2
    return b1, lookahead + 2 - b1


def coefficient(ms: float, sample_rate: float) -> float:
    return math.exp(-1000.0 / (ms * sample_rate))


def _box(x: np.ndarray, length: int) -> np.ndarray:
    padded = np.concatenate([np.ones(length - 1), x])
    c = np.cumsum(np.concatenate([[0.0], padded]))
    return (c[length:] - c[:-length]) / length


def limit(x: np.ndarray, sample_rate: float, ceiling_db: float = -1.0, lookahead_ms: float = 5.0,
          release_ms: float = 40.0, adaptive: float = 1.0,
          max_lookahead_ms: float = MAX_LOOKAHEAD_MS,
          detector: np.ndarray | None = None) -> tuple[np.ndarray, np.ndarray]:
    """Limit planar audio (channels, frames). Returns (output, applied gain).

    detector: optional peak level per frame to limit on instead of the linked
    sample peak (true-peak detection, issue #20)."""
    x = np.asarray(x, dtype=np.float64)
    c = 10.0 ** (ceiling_db / 20.0)
    d = lookahead_samples(max_lookahead_ms, sample_rate)
    lookahead = min(lookahead_samples(lookahead_ms, sample_rate), d)
    frames = x.shape[1]

    peak = np.max(np.abs(x), axis=0) if detector is None else np.asarray(detector, dtype=np.float64)
    with np.errstate(divide="ignore", invalid="ignore"):
        r = np.where(peak <= c, 1.0, c / peak)
    r = np.where(np.isfinite(peak), r, 0.0)

    padded = np.concatenate([np.ones(lookahead), r])
    h = np.min(np.lib.stride_tricks.sliding_window_view(padded, lookahead + 1), axis=1)

    att, slow_rel = coefficient(SLOW_ATTACK_MS, sample_rate), coefficient(SLOW_RELEASE_MS, sample_rate)
    rel = coefficient(release_ms, sample_rate)
    p = np.empty(frames)
    s = e = 1.0
    for n in range(frames):
        target = 1.0 - adaptive * (1.0 - h[n])
        s = target + (s - target) * (att if target < s else slow_rel)
        f = min(1.0, h[n] / s)
        e = f if f < e else f + (e - f) * rel
        p[n] = s * e

    b1, b2 = box_lengths(lookahead)
    g = _box(_box(p, b1), b2)
    r_delayed = np.concatenate([np.ones(lookahead), r])[:frames]
    g = np.minimum(g, r_delayed)

    g = np.concatenate([np.ones(d - lookahead), g])[:frames]
    delayed = np.concatenate([np.zeros((x.shape[0], d)), x], axis=1)[:, :frames]
    finite = np.isfinite(delayed)
    out = np.where(finite, np.where(finite, delayed, 0.0) * g, 0.0)   # a non-finite sample is muted
    return out, g
