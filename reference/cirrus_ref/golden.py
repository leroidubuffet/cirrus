"""Golden files: generate, write and check them.

Each golden is a raw little-endian float32 file holding planar audio
(all frames of channel 0, then channel 1, ...). tests/golden/manifest.json
describes every file. Regenerate with:

    uv run python -m cirrus_ref.golden          # write tests/golden/
    uv run python -m cirrus_ref.golden --check  # fail if they are stale
"""

from __future__ import annotations

import argparse
import json
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Callable

import functools

import numpy as np

from . import loudness, signals

GOLDEN_DIR = Path(__file__).resolve().parents[2] / "tests" / "golden"
MANIFEST = "manifest.json"

# Regenerated values may differ in the last bit across CPUs and math libraries,
# so --check compares with a tolerance instead of byte for byte.
CHECK_ATOL = 1e-6


@dataclass(frozen=True)
class Golden:
    name: str
    sample_rate: int
    description: str
    make: Callable[[], np.ndarray]


@functools.cache
def _program_measurement(sample_rate: int) -> loudness.Measurement:
    return loudness.measure(signals.program(sample_rate), sample_rate)


def _row(values) -> np.ndarray:
    return np.asarray(values, dtype=np.float32).reshape(1, -1)


def _meter_goldens(sample_rate: int) -> list[Golden]:
    m = lambda: _program_measurement(sample_rate)  # noqa: E731
    base = f"loudness/program_{sample_rate}"
    what = f"of signals.program({sample_rate}), one value per 100 ms hop"
    return [
        Golden(f"{base}_momentary", sample_rate, f"Momentary loudness (LUFS) {what}",
               lambda: _row(m().momentary)),
        Golden(f"{base}_short_term", sample_rate, f"Short-term loudness (LUFS) {what}",
               lambda: _row(m().short_term)),
        Golden(f"{base}_psr", sample_rate, f"PSR (dB) {what}",
               lambda: _row(m().psr)),
        Golden(f"{base}_summary", sample_rate,
               f"Integrated (LUFS), LRA (LU), true peak (dBTP), sample peak (dBFS), PLR (dB) "
               f"of signals.program({sample_rate})",
               lambda: _row([m().integrated, m().loudness_range, m().true_peak,
                             m().sample_peak, m().plr])),
    ]


# Every golden file the C++ tests use. Add new ones here, never edit files by hand.
GOLDENS: list[Golden] = [
    Golden("signals/sine_997hz_m20dbfs_48k", 48000,
           "997 Hz sine, -20 dBFS peak, stereo, 0.25 s",
           lambda: signals.sine(997.0, -20.0, 48000, 0.25)),
    Golden("signals/noise_m12dbfs_44k1", 44100,
           "White noise, -12 dBFS RMS, stereo, 0.25 s, seed 1",
           lambda: signals.white_noise(-12.0, 44100, 0.25, seed=1)),
    Golden("signals/lcg_seed1_head", 48000,
           "First 4096 samples of signals.lcg_noise with seed 1; pins the shared generator",
           lambda: _row(signals.lcg_noise(4096, 1))),
    *_meter_goldens(44100),
    *_meter_goldens(48000),
    *_meter_goldens(96000),
]


def _entry(g: Golden, audio: np.ndarray) -> dict:
    return {
        "file": f"{g.name}.f32",
        "sample_rate": g.sample_rate,
        "channels": int(audio.shape[0]),
        "frames": int(audio.shape[1]),
        "description": g.description,
    }


def _render() -> tuple[dict[str, np.ndarray], dict]:
    audio, manifest = {}, {"format": "float32 little-endian, planar", "goldens": {}}
    for g in GOLDENS:
        a = np.ascontiguousarray(g.make(), dtype="<f4")
        if a.ndim != 2:
            raise ValueError(f"{g.name}: expected (channels, frames), got {a.shape}")
        audio[g.name] = a
        manifest["goldens"][g.name] = _entry(g, a)
    return audio, manifest


def write(directory: Path = GOLDEN_DIR) -> None:
    audio, manifest = _render()
    for name, a in audio.items():
        path = directory / f"{name}.f32"
        path.parent.mkdir(parents=True, exist_ok=True)
        a.tofile(path)
    (directory / MANIFEST).write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n")
    # Remove files no longer listed, so stale goldens cannot linger.
    listed = {directory / f"{n}.f32" for n in audio}
    for path in directory.rglob("*.f32"):
        if path not in listed:
            path.unlink()


def check(directory: Path = GOLDEN_DIR) -> list[str]:
    """Return a list of problems; empty means the goldens are up to date."""
    audio, manifest = _render()
    problems = []
    manifest_path = directory / MANIFEST
    if not manifest_path.exists() or json.loads(manifest_path.read_text()) != manifest:
        problems.append(f"{MANIFEST} is missing or out of date")
    listed = set()
    for name, expected in audio.items():
        path = directory / f"{name}.f32"
        listed.add(path)
        if not path.exists():
            problems.append(f"{name}: missing")
            continue
        actual = np.fromfile(path, dtype="<f4")
        if actual.size != expected.size:
            problems.append(f"{name}: has {actual.size} samples, expected {expected.size}")
            continue
        expected = expected.ravel()
        # Equal infinities (silence reads -inf LUFS) match; anything else needs a finite, small error.
        same = actual == expected
        with np.errstate(invalid="ignore"):
            err = np.where(same, 0.0, np.abs(actual - expected))
        bad = ~(err <= CHECK_ATOL)
        if np.any(bad):
            worst = float(np.max(np.where(np.isnan(err), np.inf, err)))
            problems.append(f"{name}: {int(np.sum(bad))} values differ, by up to {worst:.3g}")
    for path in directory.rglob("*.f32"):
        if path not in listed:
            problems.append(f"{path.relative_to(directory)}: not produced by any generator")
    return problems


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true",
                        help="do not write; exit 1 if tests/golden/ is out of date")
    parser.add_argument("--dir", type=Path, default=GOLDEN_DIR, help=argparse.SUPPRESS)
    args = parser.parse_args(argv)

    if args.check:
        problems = check(args.dir)
        for p in problems:
            print(f"stale golden: {p}", file=sys.stderr)
        if problems:
            print("Run: uv run python -m cirrus_ref.golden", file=sys.stderr)
            return 1
        print(f"{len(GOLDENS)} golden files up to date")
        return 0

    write(args.dir)
    print(f"Wrote {len(GOLDENS)} golden files to {args.dir}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
