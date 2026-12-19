# tools

Offline tools. They link `core/`, `codec/` and `delivery/` directly, never JUCE (ADR 0005). The benchmark (`bench`) and the ABX listening tool (`blind`, [docs/listening.md](../docs/listening.md)) are cirrus-cli commands. `metrics/` holds the scripts that collect CI measurements and draw their trend ([docs/metrics.md](../docs/metrics.md)). `listening/` holds the listening test set's example manifest and its checker ([docs/listening.md](../docs/listening.md)).

## cirrus-cli

Runs the DSP core on WAV files (issue #11). It is built with the rest of the project (`-DCIRRUS_BUILD_TOOLS=ON`, the default) and ends up at `build/tools/cli/cirrus-cli`.

```sh
cirrus-cli render chain in.wav out.wav            # process a file with a core module (see `modules`)
cirrus-cli render limit-tp in.wav out.wav --format pcm16 --noise-shaping   # dithered 16-bit output
cirrus-cli measure master.wav                     # loudness, LRA, true peak, PLR, PSR
cirrus-cli measure master.wav --json              # the same, as JSON
cirrus-cli compare out.wav expected.wav --tolerance-db -120
cirrus-cli generate sine tone.wav --freq 997 --level -20 --seconds 5
cirrus-cli codec master.wav --codec aac             # encode, decode, check decoded true peak
cirrus-cli deliver master.wav --markdown-out report.md   # pass or fail per platform
cirrus-cli modules                                # what render can run
```

- **render** writes 32-bit float WAV and removes the module's latency, so output lines up with input sample for sample. `--block-size` (default 512) sets the processing block, which is useful for catching block-size bugs.
- **measure** uses `core::LoudnessMeter` (BS.1770-5, EBU Tech 3341 and 3342). `--weights 1,1,1,0,1.41,1.41` sets per-channel weights for surround files. With `--expect golden.json` it checks its readings against a golden values file instead of printing them.
- **codec** encodes and decodes in memory (AAC, Opus, Vorbis) and checks the decoded true peak against a ceiling; see `docs/codec-round-trip.md`.
- **deliver** checks a master against Spotify, Apple Music and Apple Music Dolby Atmos, with every figure labelled official, third-party or Cirrus criterion, and exports Markdown and JSON; see `docs/delivery-report.md`.
- **compare** passes if no sample differs by more than `--tolerance-db` (in dBFS; default: identical) and reports the largest and RMS differences and where the worst one is.
- **generate** writes test signals: `program` (the 20 s signal the meter goldens use), `sine`, `noise` and `silence`.

Exit codes are 0 for success or a passing check, 1 for a failed comparison and 2 for a usage or file error, so the commands can be used directly as tests.

## Golden-file tests

`tests/CMakeLists.txt` runs the CLI end to end under CTest: it generates the test programme at 44.1, 48 and 96 kHz, checks `measure` against the Python reference values in `tests/golden/loudness/`, renders the chain and compares it with its input, and checks that `compare` and `measure --expect` really fail on mismatched input. To add a test for a new module, render a golden input with it and `compare` against the expected output produced by `reference/` with a stated tolerance.
