"""Golden files: generate, write and check them.

A golden is either audio or a set of named values. Audio is a raw
little-endian float32 file (.f32) in planar order (all frames of channel 0,
then channel 1, ...). Values are a JSON object of numbers (.json), with null
standing for "no reading" (-inf, such as the loudness of silence); the CLI
tests compare `cirrus-cli measure --json` against these. tests/golden/manifest.json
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

from . import clipper, compressor, dither, eq, limiter, loudness, multiband, oversampling, signals, true_peak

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
    make: Callable[[], np.ndarray | dict[str, float]]

    @property
    def is_values(self) -> bool:
        return self.name.endswith("_values")


@functools.cache
def _program_measurement(sample_rate: int) -> loudness.Measurement:
    return loudness.measure(signals.program(sample_rate), sample_rate)


def _row(values) -> np.ndarray:
    return np.asarray(values, dtype=np.float32).reshape(1, -1)


def _meter_goldens(sample_rate: int) -> list[Golden]:
    m = lambda: _program_measurement(sample_rate)  # noqa: E731
    base = f"loudness/program_{sample_rate}"
    what = f"of signals.program({sample_rate}), one value per 10 ms hop"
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
        Golden(f"{base}_values", sample_rate,
               f"Final readings of signals.program({sample_rate}), as cirrus-cli measure --json names them",
               lambda: {
                   "momentary_lufs": float(m().momentary[-1]),
                   "short_term_lufs": float(m().short_term[-1]),
                   "integrated_lufs": m().integrated,
                   "loudness_range_lu": m().loudness_range,
                   "true_peak_dbtp": m().true_peak,
                   "sample_peak_dbfs": m().sample_peak,
                   "plr_db": m().plr,
                   "psr_db": float(m().psr[-1]),
               }),
    ]


def _oversampling_goldens(sample_rate: int, mode: str) -> list[Golden]:
    x = lambda: signals.lcg_noise(2048, 3)[np.newaxis, :] * np.float32(0.5)  # noqa: E731
    o = lambda: oversampling.Oversampler(sample_rate, mode)  # noqa: E731
    base = f"oversampling/{mode}_{sample_rate}"
    what = f"of 2048 samples of signals.lcg_noise(seed 3) at 0.5, {mode} mode at {sample_rate} Hz"
    return [
        Golden(f"{base}_up", sample_rate, f"Upsampled output {what}", lambda: o().up(x())),
        Golden(f"{base}_round_trip", sample_rate, f"Up then down {what}", lambda: o().down(o().up(x()))),
    ]


def _clipper_input() -> np.ndarray:
    """2048 samples at 192 kHz: a 3 kHz sine at 1.6 plus LCG noise at 0.2, mono."""
    n = np.arange(2048)
    tone = 1.6 * np.sin(2 * np.pi * 3000.0 * n / 192000.0)
    return (tone + 0.2 * signals.lcg_noise(2048, 5).astype(np.float64)).astype(np.float32)[np.newaxis, :]


def _clipper_goldens() -> list[Golden]:
    what = "of clipper_input (3 kHz sine at 1.6 plus LCG noise seed 5 at 0.2, 192 kHz)"
    chain = "first 4096 frames of the 48 kHz stereo program times 4, linear-phase 4x block around the clipper"

    def through_block():
        x = signals.program(48000)[:, :4096].astype(np.float64) * 4.0
        o = oversampling.Oversampler(48000, "linear", clipper.LATENCY_OVERSAMPLED)
        return o.down(clipper.clip(o.up(x), -1.0, 0.0))

    return [
        Golden("clipper/hard", 192000, f"Hard clip at -1 dBFS {what}",
               lambda: clipper.clip(_clipper_input(), -1.0, 0.0)),
        Golden("clipper/soft", 192000, f"Knee 0.5 at -1 dBFS, drive +3 dB, {what}",
               lambda: clipper.clip(_clipper_input(), -1.0, 0.5, 3.0)),
        Golden("clipper/hard_in_block_48000", 48000, f"Hard clip at -1 dBFS: {chain}", through_block),
    ]


def _limiter_input(rate: int) -> np.ndarray:
    """1 s of the stereo program times 4, from 1.5 s: crosses the first level step (0.5 to 0.125)."""
    start = rate * 3 // 2
    return signals.program(rate)[:, start:start + rate].astype(np.float64) * 4.0


def _limiter_goldens() -> list[Golden]:
    what = "1 s of the stereo program times 4 from 1.5 s"
    return [
        Golden("limiter/default_48000", 48000, f"Ceiling -1 dB, lookahead 5 ms, release 40 ms, adaptive 1: {what}",
               lambda: limiter.limit(_limiter_input(48000), 48000)[0]),
        Golden("limiter/short_44100", 44100,
               f"Ceiling -3 dB, lookahead 1.5 ms of 5, release 120 ms, adaptive 0.5: {what}",
               lambda: limiter.limit(_limiter_input(44100), 44100, -3.0, 1.5, 120.0, 0.5)[0]),
        Golden("limiter/zero_latency_96000", 96000, f"Ceiling -1 dB, no lookahead, release 10 ms: {what}",
               lambda: limiter.limit(_limiter_input(96000), 96000, -1.0, 0.0, 10.0, 1.0, max_lookahead_ms=0.0)[0]),
    ]


def _compressor_input(rate: int) -> np.ndarray:
    """2 s of the stereo program from 1 s: 1 s at 0.5, then 1 s at 0.125 (attack, then release)."""
    return signals.program(rate)[:, rate:3 * rate].astype(np.float64)


def _compressor_goldens() -> list[Golden]:
    what = "2 s of the stereo program from 1 s"
    return [
        Golden("compressor/default_48000", 48000,
               f"Threshold -18 dB, ratio 2, knee 6 dB, attack 30 ms, release 200 ms, adaptive 1, RMS 5 ms: {what}",
               lambda: compressor.compress(_compressor_input(48000), 48000)[0]),
        Golden("compressor/hard_44100", 44100,
               f"Threshold -30 dB, ratio 8, no knee, attack 1 ms, release 50 ms, adaptive 0, makeup +6 dB, "
               f"peak detector: {what}",
               lambda: compressor.compress(_compressor_input(44100), 44100, -30.0, 8.0, 0.0, 1.0, 50.0, 0.0,
                                           6.0, rms_ms=0.0)[0]),
        Golden("compressor/parallel_96000", 96000,
               f"Threshold -24 dB, ratio 4, knee 12 dB, attack 10 ms, release 300 ms, adaptive 0.5, makeup +3 dB, "
               f"mix 0.5, sidechain high-pass 100 Hz, RMS 20 ms: {what}",
               lambda: compressor.compress(_compressor_input(96000), 96000, -24.0, 4.0, 12.0, 10.0, 300.0, 0.5,
                                           3.0, 0.5, 100.0, 20.0)[0]),
    ]


MULTIBAND_THREE = ([150.0, 2500.0], [
    {"threshold_db": -24.0, "ratio": 3.0, "attack_ms": 50.0, "release_ms": 300.0, "rms_ms": 20.0},
    {"threshold_db": -20.0, "ratio": 2.0},
    {"threshold_db": -22.0, "ratio": 3.0, "attack_ms": 10.0, "release_ms": 100.0},
])
MULTIBAND_FOUR = ([80.0, 600.0, 5000.0], [
    {"threshold_db": -30.0, "ratio": 4.0, "knee_db": 0.0, "rms_ms": 0.0, "adaptive": 0.0},
    {"threshold_db": -26.0, "ratio": 2.5, "makeup_db": 2.0, "sidechain_hz": 200.0},
    {"ratio": 1.0},
    {"threshold_db": -28.0, "ratio": 6.0, "attack_ms": 2.0, "release_ms": 60.0, "mix": 0.5},
])


def _multiband_goldens() -> list[Golden]:
    what = "2 s of the stereo program from 1 s"
    return [
        Golden("multiband/three_48000", 48000,
               f"LR4 at 150 and 2500 Hz; bands -24 dB 3:1 RMS 20 ms, -20 dB 2:1, -22 dB 3:1 fast: {what}",
               lambda: multiband.compress(_compressor_input(48000), 48000, *MULTIBAND_THREE)[0]),
        Golden("multiband/four_44100", 44100,
               f"LR4 at 80, 600 and 5000 Hz; peak, sidechain and makeup, neutral, parallel bands: {what}",
               lambda: multiband.compress(_compressor_input(44100), 44100, *MULTIBAND_FOUR)[0]),
        Golden("multiband/linear_three_48000", 48000,
               f"As three_48000 with linear-phase crossovers (output delayed by 4608 samples): {what}",
               lambda: multiband.compress(_compressor_input(48000), 48000, *MULTIBAND_THREE, phase="linear")[0]),
        Golden("multiband/linear_four_96000", 96000,
               f"As four_44100's settings at 96 kHz with linear-phase crossovers (delayed by 9216 samples): {what}",
               lambda: multiband.compress(_compressor_input(96000), 96000, *MULTIBAND_FOUR, phase="linear")[0]),
        Golden("multiband/neutral_96000", 96000, f"LR4 at 300 Hz, both bands ratio 1 (the allpassed input): {what}",
               lambda: multiband.compress(_compressor_input(96000), 96000, [300.0], [{"ratio": 1.0}] * 2)[0]),
    ]


EQ_BANDS = [
    {"kind": "high_pass", "freq": 30.0, "q": 0.7071},
    {"kind": "low_shelf", "freq": 120.0, "gain_db": 2.0, "q": 0.7, "placement": "mid"},
    {"kind": "bell", "freq": 400.0, "gain_db": -3.0, "q": 1.2},
    {"kind": "bell", "freq": 3000.0, "gain_db": 2.5, "q": 0.9, "placement": "side"},
    {"kind": "high_shelf", "freq": 10000.0, "gain_db": 3.0, "q": 0.7},
    {"kind": "bell", "freq": 16000.0, "gain_db": -4.0, "q": 2.0, "placement": "left"},
    {"kind": "low_pass", "freq": 19000.0, "q": 0.7071, "placement": "right"},
    {"kind": "bell", "freq": 1000.0, "gain_db": 0.0, "q": 1.0},
]


def _eq_goldens() -> list[Golden]:
    def make(rate):
        return lambda: eq.equalize(signals.program(rate)[:, rate:2 * rate].astype(np.float64), rate, EQ_BANDS)

    what = ("high-pass 30 Hz, low shelf +2 dB mid, bell -3 dB 400 Hz, bell +2.5 dB 3 kHz side, high shelf "
            "+3 dB 10 kHz, bell -4 dB 16 kHz left, low-pass 19 kHz right, a neutral bell: 1 s of the stereo "
            "program from 1 s")
    def make_linear(rate, channels):
        return lambda: eq.equalize_linear(
            signals.program(rate)[:channels, rate:2 * rate].astype(np.float64), rate, EQ_BANDS)

    return [
        *(Golden(f"eq/eight_{rate}", rate, f"Eight bands, {what}", make(rate)) for rate in (44100, 48000, 96000)),
        *(Golden(f"eq/linear_eight_{rate}", rate, f"Linear phase, delayed by D + P: eight bands, {what}",
                 make_linear(rate, 2)) for rate in (48000, 96000)),
        Golden("eq/linear_mono_44100", 44100, f"Linear phase, mono (the left channel): eight bands, {what}",
               make_linear(44100, 1)),
    ]


def _true_peak_goldens() -> list[Golden]:
    def half(rate):
        return _limiter_input(rate)[:, : rate // 2]

    def safety(rate):
        x = half(rate)
        return true_peak.limit_with_detector(x, rate, true_peak.meter_kernel(), 8, -1.0 - true_peak.SAFETY_MARGIN_DB,
                                             true_peak.SAFETY_LOOKAHEAD_MS, true_peak.SAFETY_RELEASE_MS, 0.0,
                                             true_peak.SAFETY_LOOKAHEAD_MS)

    what = "0.5 s of the stereo program times 4 from 1.5 s"
    return [
        Golden("true_peak/limit_44100", 44100, f"Delivery limiter, -1 dBTP, defaults: {what}",
               lambda: true_peak.limit(half(44100), 44100)),
        Golden("true_peak/limit_48000", 48000, f"Delivery limiter, -1 dBTP, defaults: {what}",
               lambda: true_peak.limit(half(48000), 48000)),
        Golden("true_peak/limit_96000", 96000, f"Delivery limiter, -2 dBTP, lookahead 2 ms, release 100 ms: {what}",
               lambda: true_peak.limit(half(96000), 96000, -2.0, 2.0, 100.0, 1.0)),
        Golden("true_peak/safety_48000", 48000, f"Safety stage alone (8x meter-kernel detector): {what}",
               lambda: safety(48000)),
    ]


def _dither_input(rate: int) -> np.ndarray:
    """0.25 s of the stereo program times 2^-6: exact in float32, so C++ starts from the same values."""
    return signals.program(rate)[:, : rate // 4].astype(np.float64) * 2.0 ** -6


def _dither_goldens() -> list[Golden]:
    what = "0.25 s of the stereo program times 2^-6"
    return [
        Golden("dither/flat16_44100", 44100, f"16-bit TPDF, no shaping: {what}",
               lambda: dither.reduce(_dither_input(44100), 44100, 16)),
        Golden("dither/shaped16_44100", 44100, f"16-bit TPDF, Lipshitz 5-tap shaping: {what}",
               lambda: dither.reduce(_dither_input(44100), 44100, 16, shaped=True)),
        Golden("dither/shaped16_96000", 96000, f"16-bit TPDF, second-order shaping: {what}",
               lambda: dither.reduce(_dither_input(96000), 96000, 16, shaped=True)),
        Golden("dither/flat24_48000", 48000, f"24-bit TPDF, no shaping: {what}",
               lambda: dither.reduce(_dither_input(48000), 48000, 24)),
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
    *_oversampling_goldens(44100, "linear"),
    *_oversampling_goldens(44100, "iir"),
    *_oversampling_goldens(96000, "linear"),
    *_oversampling_goldens(96000, "iir"),
    *_clipper_goldens(),
    *_limiter_goldens(),
    *_compressor_goldens(),
    *_multiband_goldens(),
    *_eq_goldens(),
    *_true_peak_goldens(),
    *_dither_goldens(),
]


def _file(g: Golden) -> str:
    return f"{g.name}.json" if g.is_values else f"{g.name}.f32"


def _json_number(v: float) -> float | None:
    return float(v) if np.isfinite(v) else None


def _render() -> tuple[dict[str, np.ndarray | dict], dict]:
    data, manifest = {}, {"format": "audio: float32 little-endian, planar (.f32); values: JSON, null for -inf (.json)",
                          "goldens": {}}
    for g in GOLDENS:
        made = g.make()
        entry = {"file": _file(g), "sample_rate": g.sample_rate, "description": g.description}
        if g.is_values:
            if not isinstance(made, dict):
                raise ValueError(f"{g.name}: a _values golden must return a dict")
            data[g.name] = {k: _json_number(v) for k, v in made.items()}
        else:
            a = np.ascontiguousarray(made, dtype="<f4")
            if a.ndim != 2:
                raise ValueError(f"{g.name}: expected (channels, frames), got {a.shape}")
            data[g.name] = a
            entry |= {"channels": int(a.shape[0]), "frames": int(a.shape[1])}
        manifest["goldens"][g.name] = entry
    return data, manifest


def _golden_files(directory: Path) -> list[Path]:
    return [p for p in directory.rglob("*") if p.suffix in (".f32", ".json") and p.name != MANIFEST]


def write(directory: Path = GOLDEN_DIR) -> None:
    data, manifest = _render()
    listed = set()
    for g in GOLDENS:
        path = directory / _file(g)
        path.parent.mkdir(parents=True, exist_ok=True)
        listed.add(path)
        if g.is_values:
            path.write_text(json.dumps(data[g.name], indent=2, sort_keys=True) + "\n")
        else:
            data[g.name].tofile(path)
    (directory / MANIFEST).write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n")
    # Remove files no longer listed, so stale goldens cannot linger.
    for path in _golden_files(directory):
        if path not in listed:
            path.unlink()


def _close(actual: np.ndarray, expected: np.ndarray) -> tuple[int, float]:
    """Number of values outside CHECK_ATOL and the worst error. Equal infinities match."""
    same = actual == expected
    with np.errstate(invalid="ignore"):
        err = np.where(same, 0.0, np.abs(actual - expected))
    bad = ~(err <= CHECK_ATOL)
    worst = float(np.max(np.where(np.isnan(err), np.inf, err))) if np.any(bad) else 0.0
    return int(np.sum(bad)), worst


def check(directory: Path = GOLDEN_DIR) -> list[str]:
    """Return a list of problems; empty means the goldens are up to date."""
    data, manifest = _render()
    problems = []
    manifest_path = directory / MANIFEST
    if not manifest_path.exists() or json.loads(manifest_path.read_text()) != manifest:
        problems.append(f"{MANIFEST} is missing or out of date")
    listed = set()
    for g in GOLDENS:
        path = directory / _file(g)
        listed.add(path)
        if not path.exists():
            problems.append(f"{g.name}: missing")
            continue
        if g.is_values:
            actual, expected = json.loads(path.read_text()), data[g.name]
            if set(actual) != set(expected):
                problems.append(f"{g.name}: keys differ")
                continue
            to_array = lambda d: np.array([-np.inf if d[k] is None else d[k] for k in sorted(d)])  # noqa: E731
            bad, worst = _close(to_array(actual), to_array(expected))
        else:
            actual, expected = np.fromfile(path, dtype="<f4"), data[g.name].ravel()
            if actual.size != expected.size:
                problems.append(f"{g.name}: has {actual.size} samples, expected {expected.size}")
                continue
            bad, worst = _close(actual, expected)
        if bad:
            problems.append(f"{g.name}: {bad} values differ, by up to {worst:.3g}")
    for path in _golden_files(directory):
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
