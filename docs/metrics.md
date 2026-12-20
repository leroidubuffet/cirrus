# CI metrics and trends

Every CI run measures the DSP the same way, on all three build platforms, and keeps the figures (issue #14). A gate tells you whether a run passes; the trend tells you whether something drifted while still passing, and which commit moved it.

## What is measured

| Group | Metrics | Source | Limit |
|---|---|---|---|
| Loudness conformance | cases failed; the largest error as a share of its tolerance | `cirrus-cli conformance` at 48 kHz ([conformance.md](conformance.md)) | 0 failed; under 1 |
| True-peak meter error | worst under-read and over-read up to 20 kHz, at 44.1, 48 and 96 kHz | `cirrus-cli truepeak-error` ([true-peak.md](true-peak.md)) | the published under-read |
| True-peak gate | the loudest output of the stress suite; signals over the ceiling; the loudest decoded AAC 256 and Vorbis 320 output | `cirrus-cli truepeak-gate` ([true-peak-limiting.md](true-peak-limiting.md)) | −1 dBTP; 0 signals |
| Load | share of one core for the limiter, the chain and the full plugin at 44.1 to 192 kHz; render speed of the full chain at 48 kHz | `cirrus-cli bench` ([performance.md](performance.md)) | budgets in performance.md, checked by bench itself |
| Callback time | 99.9th percentile and worst callback at 64 samples and 48 kHz | `cirrus-cli bench` | as above |
| Aliasing | the worst alias of each nonlinear module at 1, 5 and 9 kHz | `cirrus-cli aliasing` (below) | per module, below |
| Golden deltas | the largest difference between each C++ module and its Python reference golden file; the worst as a share of its tolerance | the golden unit tests | each test's tolerance |

Loads and callback times come from shared CI runners, so they vary from run to run; the trend only flags them when they move by more than 25 %. The reference figures for those come from `bench` on the reference machines (#6). Every other metric is deterministic, and the trend flags any change.

## Aliasing

`cirrus-cli aliasing` measures the C++ modules the plugin ships, with the method of the Python reference (`reference/cirrus_ref/aliasing.py`):

1. A sine at a bin-centred 1, 5 or 9 kHz, at amplitude 2.0 (7 dB over a −1 dBFS ceiling), goes through the module at 48 kHz.
2. The first 8192 output samples are skipped, so filters have settled.
3. The rest is windowed (Kaiser, β 20) and the spectrum searched from 20 Hz to 20 kHz for the strongest component that is not a harmonic of the sine, more than 12 bins from any harmonic.

The figure is in dB relative to the fundamental; lower is better. Before it measures anything, the command checks its own analysis: a sine plus a component at exactly −80 dB must read −80 dB within 0.05 dB, and a clean sine must read below −120 dB. Otherwise it stops with an error rather than report figures it cannot trust.

| Module | 1 kHz | 5 kHz | 9 kHz | Limit (1 / 5 / 9 kHz) |
|---|---|---|---|---|
| `clip-hard` | −102.7 dB | −81.6 dB | −71.7 dB | −100 / −80 / −70 dB |
| `clip-soft` (knee 0.5) | −142.5 dB | −104.8 dB | −89.6 dB | −120 / −101 / −86 dB |
| `limit` (sample peak) | −78.5 dB | −78.5 dB | −159.7 dB | −75 / −75 / −120 dB |
| `compress` (defaults, RMS detector) | −129.9 dB | −144.1 dB | −152.4 dB | −120 dB |
| `compress-peak` (defaults, peak detector) | −83.7 dB | −83.8 dB | −96.8 dB | −80 / −80 / −93 dB |
| `compress-fast` (fast and hard, peak detector) | −59.7 dB | −59.6 dB | −68.2 dB | −56 / −56 / −65 dB |
| `multiband` (defaults, three bands) | −130.7 dB | −145.2 dB | −151.7 dB | −120 dB |
| `multiband-linear` (defaults, linear phase) | −130.8 dB | −145.4 dB | −152.5 dB | −120 dB |
| `limit-tp` (delivery limiter) | −147.4 dB | −147.3 dB | −166.5 dB | −120 dB |
| `chain` (defaults) | −147.4 dB | −147.3 dB | −166.5 dB | −120 dB |

Measured on an Apple M2. The clipper figures agree with the Python reference's published table ([clipper.md](clipper.md)) to within 0.3 dB, and its limits are the Python tests'. The other limits sit about 3 dB above the first measurement, to catch regressions rather than grade the module, and never below −120 dB: past that, figures are rounding noise that differs between compilers and processors.

The weakest figures come from modules that run at the base rate. The sample-peak limiter and the compressor's peak detector follow the largest sample, which drifts as a sine slides past the sample grid; the fast compressor's gain also follows the waveform within each cycle. None of them is a default: the delivery chain uses the true-peak limiter, and the compressor an RMS detector ([compressor.md](compressor.md)). The M2 gate (#39) asks for published figures for every nonlinear module: each new module adds its rows here and in `tools/cli/src/Aliasing.cpp`.

## How the export works

1. The build jobs write one JSON file per measurement. The golden unit tests append a JSON line per comparison to the file named by `CIRRUS_GOLDEN_DELTAS` (`goldenDelta` in `tests/support/Golden.h`); without that variable they record nothing.
2. `tools/metrics/collect.py` reads whichever of those files exist and writes `metrics.json`: the commit, platform and version, the files it did not find, and every metric with its unit, better direction, limit and whether it is noisy. It runs even when a gate failed, so the failing run shows up in the trend. Each job uploads it as `metrics-<runner>`.
3. The **Metrics trend** job runs after the builds:
   - **On main**, it downloads the `metrics-history` artifact the previous main run left, adds this run's three metrics files with `tools/metrics/trend.py update`, and uploads the history again with `trend.html`. Each upload keeps the artifact for 90 days, and every main run renews it, so the history keeps growing; it holds the newest 400 runs per platform. The step summary lists what changed against the previous main run.
   - **On a pull request**, it compares this run's metrics with the newest main entry and lists every metric that got worse, better or changed, and any past its limit, in the step summary.

## Looking at the trend

Open the newest main run of the CI workflow, download `metrics-history` and open `trend.html`. It shows every metric with its limit, the newest value per platform and a sparkline of the history, with a dashed line at the limit. Or locally:

```sh
gh run download <run id> -n metrics-history -D history
open history/trend.html
```

`trend.py render --history history/history.json --html trend.html` redraws it from a history; `trend.py update` adds metrics files to one. Both scripts use only the Python standard library.

## Adding a metric

Write it to a JSON file from the job, read it in `collect.py` with an id, a group, a unit, a better direction, a limit if a gate has one, and `noisy=True` for timings, and add a test in `tools/metrics/test_metrics.py`. Ids must stay stable: a renamed id starts a new line in the trend, and the old one shows as removed.
