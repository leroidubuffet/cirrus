# True-peak gate (M1)

The first M1 gate (issue #28) asks two things of the delivery limiter:

1. **No overshoot above the ceiling** on near-Nyquist sines, squares and clipped content.
2. **Codec overs reported correctly.**

`cirrus-cli truepeak-gate` checks the first. CI runs it on every build, writes the table to the job summary and uploads `truepeak-gate.json`. The `codec_overs_reported_*` tests check the second.

## 1. The ceiling holds

The stress suite is in `tests/support/StressSignals.h`. It consists of:
- sines from 997 Hz to 21.5 kHz;
- the fs/4 pattern;
- naive squares;
- a chirp to 0.497 fs;
- white and clipped noise;
- impulses;
- high-frequency tone bursts.

Each is 1 s of stereo, driven 6 to 26 dB over the ceiling. Every signal goes through `core::TruePeakLimiter` at a −1 dBTP ceiling with default settings, at 44.1, 48 and 96 kHz. Its output is measured with Cirrus's BS.1770-5 meter. The gate fails if any output reads above the ceiling.

**Result: 39 of 39 hold.** The highest output is −1.00 dBTP; how the limiter keeps it there is in `docs/true-peak-limiting.md`.

The gate measures with the BS.1770 meter, the same meter the platforms name. An ideal reconstruction of dense content within about 2 kHz of Nyquist can still read slightly higher, as `docs/true-peak-limiting.md` explains.

## 2. Codec overs are reported correctly

A ceiling cannot promise what a lossy encoder does. So the gate also encodes every limited output with the codecs the platforms stream, AAC 256 and Vorbis 320, and reports the decoded true peak. These cells are reported, not failed.

"Correctly" is tested end to end by `tests/cli/CodecOversReported.cmake`, for Vorbis everywhere and AAC on macOS and Windows:

- `cirrus-cli codec` encodes the test program limited to −1 dBTP and writes the decoded file. Then `cirrus-cli measure` reads that file independently. The two true peaks must agree, so the reported figure is the decoded audio's own, not the master's.
- `over` must be true exactly when that true peak is above the ceiling, and the exit code must agree: 1 if over, 0 if not. This is checked at −1 dBTP, where these encodes go over, and at +3 dBTP, where nothing does.

The delivery report (`docs/delivery-report.md`) uses the same round trip and the same meter for its codec checks.

## Results

Measured on an M2 Mac with AudioToolbox AAC and libvorbis 1.3.7. "over" means above the −1 dBTP ceiling, and "clips" means above 0 dBTP. 96 kHz outputs are encoded at 48 kHz, as the platforms do. That is why content above 24 kHz, such as the 96 kHz fs/4 pattern, disappears in the encode.

| Rate | Signal | Input dBTP | Output dBTP | Ceiling holds | AAC 256 dBTP | Vorbis 320 dBTP |
|---|---|---|---|---|---|---|
| 44100 | sine 997 Hz | 6.02 | -1.03 | yes | -1.03 | -0.96 over |
| 44100 | sine 10000 Hz | 6.02 | -1.03 | yes | -0.55 over | -0.87 over |
| 44100 | sine 19000 Hz | 6.02 | -1.03 | yes | -0.85 over | -0.93 over |
| 44100 | sine 20000 Hz | 6.02 | -1.04 | yes | -0.65 over | -0.87 over |
| 44100 | sine 21500 Hz | 6.02 | -4.15 | yes | -4.08 | -3.97 |
| 44100 | quarter-rate pattern | 9.03 | -1.04 | yes | -0.81 over | -0.78 over |
| 44100 | square 1000 Hz | 8.11 | -1.10 | yes | -1.04 | -0.88 over |
| 44100 | square 7000 Hz | 9.97 | -1.46 | yes | -1.32 | -1.34 |
| 44100 | chirp to Nyquist | 9.54 | -1.04 | yes | -1.03 | -1.03 |
| 44100 | white noise | 25.87 | -1.00 | yes | -0.85 over | -0.79 over |
| 44100 | clipped noise | 13.38 | -1.08 | yes | -0.33 over | -0.26 over |
| 44100 | impulses | 12.04 | -1.17 | yes | -1.19 | -1.14 |
| 44100 | HF tone bursts | 11.61 | -1.00 | yes | -0.89 over | -0.95 over |
| 48000 | sine 997 Hz | 6.02 | -1.03 | yes | -0.88 over | -0.93 over |
| 48000 | sine 10000 Hz | 6.02 | -1.03 | yes | -0.94 over | -0.91 over |
| 48000 | sine 19000 Hz | 6.02 | -1.03 | yes | -0.96 over | -0.86 over |
| 48000 | sine 20000 Hz | 6.02 | -1.03 | yes | -0.79 over | -0.87 over |
| 48000 | sine 21500 Hz | 6.02 | -1.03 | yes | -0.44 over | -0.75 over |
| 48000 | quarter-rate pattern | 9.03 | -1.04 | yes | -0.75 over | -0.88 over |
| 48000 | square 1000 Hz | 8.11 | -1.09 | yes | -1.06 | -0.92 over |
| 48000 | square 7000 Hz | 9.40 | -1.10 | yes | -1.00 | -0.78 over |
| 48000 | chirp to Nyquist | 9.54 | -1.04 | yes | 0.56 clips | -0.96 over |
| 48000 | white noise | 25.87 | -1.00 | yes | -0.30 over | -0.87 over |
| 48000 | clipped noise | 13.38 | -1.07 | yes | -0.63 over | 0.94 clips |
| 48000 | impulses | 12.04 | -1.17 | yes | -2.19 | -1.12 |
| 48000 | HF tone bursts | 10.30 | -1.09 | yes | -0.37 over | -0.99 over |
| 96000 | sine 997 Hz | 6.02 | -1.03 | yes | -0.88 over | -0.93 over |
| 96000 | sine 10000 Hz | 6.02 | -1.03 | yes | -0.93 over | -0.91 over |
| 96000 | sine 19000 Hz | 6.02 | -1.03 | yes | -0.95 over | -0.84 over |
| 96000 | sine 20000 Hz | 6.02 | -1.03 | yes | -0.82 over | -0.87 over |
| 96000 | sine 21500 Hz | 6.02 | -1.03 | yes | -4.19 | -4.56 |
| 96000 | quarter-rate pattern | 9.03 | -1.04 | yes | -127.41 | -117.88 |
| 96000 | square 1000 Hz | 8.10 | -1.04 | yes | -1.54 | -1.42 |
| 96000 | square 7000 Hz | 8.73 | -1.39 | yes | -1.78 | -1.67 |
| 96000 | chirp to Nyquist | 9.54 | -1.04 | yes | -1.01 | -0.89 over |
| 96000 | white noise | 25.87 | -1.00 | yes | -2.95 | -2.87 |
| 96000 | clipped noise | 13.44 | -1.07 | yes | -2.67 | -3.39 |
| 96000 | impulses | 12.04 | -1.17 | yes | -8.20 | -7.86 |
| 96000 | HF tone bursts | 10.26 | -1.00 | yes | -0.23 over | -0.82 over |

**What the codec columns show:**
- **Overs are the rule:** 49 of 78 encodes go over −1 dBTP after limiting exactly to it.
- **Two encodes clip:** the 48 kHz chirp to Nyquist through AAC reaches +0.56 dBTP, and the 48 kHz clipped noise through Vorbis reaches +0.94 dBTP.
- **The cause:** near-Nyquist and dense, clipped content are where encoders move peaks most.

This is why delivery needs the codec check and not just a ceiling. A master meant for streaming should have its encodes checked (`cirrus-cli deliver`) and, if needed, a lower ceiling.
