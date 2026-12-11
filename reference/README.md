# reference

Python prototypes of each Cirrus algorithm, and the golden files the C++ code is tested against.

The workflow for every DSP feature is the same: prototype it here, write its expected output to `tests/golden/`, then implement it in `core/` and test that the C++ output matches the golden file within a stated tolerance.

## Setup

The environment is managed with [uv](https://docs.astral.sh/uv/). Python and every dependency are pinned: `.python-version` sets the interpreter and `uv.lock` the exact package versions.

```sh
cd reference
uv sync --locked        # creates .venv with the pinned versions
uv run pytest           # tests the Python reference code
```

`uv sync` downloads the pinned Python if it is not installed. Nothing is installed system-wide.

## Golden files

```sh
uv run python -m cirrus_ref.golden          # regenerate tests/golden/
uv run python -m cirrus_ref.golden --check  # exit 1 if tests/golden/ is out of date
```

Every golden file is listed in `GOLDENS` in `cirrus_ref/golden.py`. To add one, add an entry there, regenerate, and commit the new files together with the code that uses them. Never edit a golden file by hand: regenerating removes any file that no generator produces.

A golden is either audio or a set of named values. Audio files (`.f32`) are raw little-endian float32 in planar order (all frames of channel 0, then channel 1, and so on); the C++ tests load them with `tests/support/Golden.h`. Value files (`.json`, names ending in `_values`) hold named numbers, with `null` for "no reading" such as the loudness of silence; `cirrus-cli measure --expect` checks against them. `tests/golden/manifest.json` describes every file.

`--check` compares with a tolerance of 1e-6, because regenerating on another CPU can change the last bit of a value. CI runs `pytest` and `--check` on every pull request, so a change to the reference code that is not reflected in the committed golden files fails the build.

## Updating dependencies

```sh
uv lock --upgrade-package numpy   # or edit pyproject.toml, then: uv lock
uv run python -m cirrus_ref.golden --check
```

If an upgrade changes the golden output, regenerate and explain why in the pull request.

## Layout

| Path | Contents |
|---|---|
| `cirrus_ref/signals.py` | Deterministic test signals, including the LCG noise and 20 s programme that `tests/support/TestSignals.h` reproduces bit for bit |
| `cirrus_ref/loudness.py` | BS.1770-5 loudness and true-peak meter (momentary, short-term, integrated, LRA, true peak, PLR, PSR); reference for `core/.../LoudnessMeter.h` |
| `cirrus_ref/golden.py` | Golden file registry, writer and checker |
| `tests/` | pytest tests for the reference code |
