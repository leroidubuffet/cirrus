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

import numpy as np

from . import signals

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


# Every golden file the C++ tests use. Add new ones here, never edit files by hand.
GOLDENS: list[Golden] = [
    Golden("signals/sine_997hz_m20dbfs_48k", 48000,
           "997 Hz sine, -20 dBFS peak, stereo, 0.25 s",
           lambda: signals.sine(997.0, -20.0, 48000, 0.25)),
    Golden("signals/noise_m12dbfs_44k1", 44100,
           "White noise, -12 dBFS RMS, stereo, 0.25 s, seed 1",
           lambda: signals.white_noise(-12.0, 44100, 0.25, seed=1)),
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
        err = float(np.max(np.abs(actual - expected.ravel()))) if actual.size else 0.0
        if err > CHECK_ATOL:
            problems.append(f"{name}: differs by up to {err:.3g}")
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
