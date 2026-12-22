# Changelog

Every release has a section here, headed `## [version]` exactly as the tag names it without the `v`. The release workflow copies that section into the GitHub release notes and refuses to publish a tag that has none (docs/releasing.md). Work merged since the last release goes under `## [Unreleased]` and is renamed when the tag is cut.

## [Unreleased]

### Full chain (M2)

- Wideband compressor: log-domain gain computer with a soft knee, program-dependent release, RMS or peak detection, sidechain high-pass, makeup and parallel mix; its aliasing is measured with the other modules (#34).
- Multiband compressor on fourth-order Linkwitz-Riley crossovers, up to four bands that sum flat, with gliding crossover changes (#34).
- Linear-phase crossovers with the same band magnitudes, summing to a pure delay, at a constant latency of about 107 ms at 48 kHz (#34, #92).
- Parametric EQ: eight bands of matched second-order filters that keep their shape up to Nyquist, each on stereo, left, right, mid or side (#32).
- Linear-phase EQ: each band's magnitude with no phase, M/S bands included, at the linear-phase crossovers' constant latency; neutral settings give the input delayed, bit for bit (#32).
- Linear-phase engines in real time: each block's convolution spread over the next block's callbacks, and filter design on a shared, low-priority worker pool, so the worst callback at 64 samples stays near 0.02 to 0.04 ms while settings move; the bench measures it (#92).

### Delivery limiter (M1)

- Clipper with antiderivative antialiasing on a shared oversampled block (#17, #18).
- Two-stage lookahead limiter with true-peak detection at 8x and a measuring safety stage (#19, #20).
- TPDF dither with optional noise shaping (#21).
- Codec round trip through AAC, Opus and Vorbis, with codec overs in the delivery checks (#22, #28).
- Delivery report and platform targets, in JSON, Markdown and text (#23).
- In the plugin: A/B, delta listening, platform preview, translation checks and the Issues panel (#24, #25, #54).
- The true-peak method and its measured error are published and shown in the plugin (#50).
- Constant latency, reported correctly in every configuration; switching modules during playback crossfades and loses no audio (#29, #53).
- Performance gate: CPU share, worst callback and load time (#30).
- Release pipeline: installers for macOS and Windows, source archive and notes; beta and stable channels with build-time feature flags (#26).
- Closed beta: session and bug report forms, a tester guide and beta metrics (#27).
- `cirrus-cli blind`: blind, loudness-matched ABX tests between any two renders (#27).
- Listening test set: a manifest format with the categories a set must cover, a checker for the manifest and its audio, and a listening log template (#15).

### Foundations (M0)

- BS.1770-5 loudness meter, conformant with EBU Tech 3341 and 3342 (#13, #16).
- `cirrus-cli`, the offline renderer and golden-file runner (#11).
- Python reference implementation and golden files (#12).
- VST3, AU, CLAP and Standalone builds validated in CI with pluginval, auval and clap-validator.
- CI metrics on every run, with a trend across runs: conformance, true-peak error and gate, load, callback times, golden deltas and the aliasing of every nonlinear module, measured on the C++ with `cirrus-cli aliasing` (#14).
