# Loudness meter conformance

The M0 gate (issue #16) requires the meter to pass the minimum-requirement tests of EBU Tech 3341 (loudness metering, "EBU Mode") and EBU Tech 3342 (loudness range), both in their 2023 versions.

## Two sources of test signals

The EBU publishes the test signals as a ZIP of WAV files, but its [terms of use](https://tech.ebu.ch/files/live/sites/tech/files/shared/testmaterial/use%20of%20EBU%20AUDIO%20test%20sequences.pdf) (version 1.0, July 2019) allow them only "within the frame of internal Research and Development operations", forbid "business, commercial or for-profit activities", and forbid copying, publishing or distributing them. So Cirrus splits the suite in two:

| | Cases | Where it runs | How |
|---|---|---|---|
| Synthesized | Tech 3341 cases 1 to 6 and 9 to 23; Tech 3342 cases 1 to 4 (25 cases) | CI, on every pull request, on every platform | `cirrus-cli conformance` generates each signal from its description in Table 1 of the specification |
| Official files | All of the above plus the four authentic-programme recordings: Tech 3341 cases 7 and 8, Tech 3342 cases 5 and 6 | Locally, by a maintainer who has downloaded the set | `tools/ebu-official.sh <folder>` |

Both use the same expected values and tolerances, taken from the specifications: ±0.1 LU for momentary, short-term and integrated loudness; +0.2/−0.4 dB for true peak; ±1 LU for loudness range.

## Running it

```sh
cirrus-cli conformance                       # synthesized cases at 48 kHz
cirrus-cli conformance --rate 96000          # the same cases at another rate
cirrus-cli conformance --json-out r.json     # machine-readable results
tools/ebu-official.sh ~/Downloads/ebu-loudness-test-setv05
```

CTest runs the synthesized suite at 44.1, 48 and 96 kHz. In CI, each build job runs it at 48 kHz, writes a results table to the run summary and uploads the JSON as the `conformance-<runner>` artifact (kept 90 days). The official-file results are recorded in [`conformance/ebu-official-results.md`](conformance/ebu-official-results.md) when a maintainer runs the script.

To use the official files: download `ebu-loudness-test-setv05.zip` from the [EBU test set page](https://tech.ebu.ch/publications/ebu_loudness_test_set), read and accept the terms, and unzip it outside the repository or into `ebu-test-set/`, which git ignores. The script finds the files by name (for example `seq-3341-7_seq-3342-5-24bit.wav` counts for both 3341 case 7 and 3342 case 5) and writes only the results table to the repository.

## How the synthesized cases follow the specification

- Tones are 1 kHz sines at the stated peak level, in phase on both channels and continuous in phase across segments. Case 6 uses five channels with weights 1, 1, 1, 1.41 and 1.41.
- Cases 10 and 13 measure 20 separate signals with a fresh meter each, as file-based meters do; cases 11 and 14 measure one long signal and take the highest reading during each tone, as live meters do. Cirrus is both, so it runs both.
- True-peak cases 15 to 19 are one-second sines with 10 ms raised-cosine fades. Cases 20 to 23 are built at 4 fs: a 0.5 FFS sine at fs/6 containing one period of a 1.0 FFS sine at fs/4, inserted at a zero crossing so the signal stays continuous, then low-pass filtered (511-tap Kaiser-windowed sinc, cut-off 0.45 fs) and decimated with offsets 0 to 3.

## What the suite changed in the meter

Running these cases exposed two choices in the first meter (#13) that the tests would have failed:

1. **Update rate.** Momentary and short-term loudness updated every 100 ms. Cases 13 and 14 start 400 ms bursts at 20 ms offsets, so a 100 ms update can miss 40 ms of a burst and read 0.46 dB low against a ±0.1 dB tolerance. The meter now updates every 10 ms. Integrated loudness and loudness range still use blocks every 100 ms, the 75 % overlap BS.1770 specifies.
2. **True-peak oversampling.** (The method and its measured error are in [true-peak.md](true-peak.md).) BS.1770-5 allows 2x oversampling at 96 kHz, but at 96 kHz cases 21 and 23 then read −0.55 dBTP against a −0.4 dB limit. The meter now oversamples 4x at every rate, and the suite passes at 44.1, 48, 88.2, 96 and 192 kHz.

Loudness range also now keeps short-term blocks at or above each gate (`>=`), as the MATLAB code in Tech 3342 does; integrated loudness keeps the strict `>` of BS.1770.
