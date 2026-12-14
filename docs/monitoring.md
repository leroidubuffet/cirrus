# A/B, delta and platform preview

Issue #24 asks for honest comparisons. A louder version almost always sounds better, so a limiter can only be judged fairly at matched loudness. The monitoring lives in `core::Chain`, set through `MonitorSettings`. The plugin's editor has four controls for it: Listen, Level, Freeze level and Mono. The platform the preview plays is the destination chosen at the top of the editor (`docs/ui/m1-ui-spec.md`). Mono folds whatever is heard to (L + R) / 2 on both sides, for the translation checks (`docs/translation-checks.md`).

These are deliberately not host parameters. Monitoring is not part of the sound, so it should be neither automated nor saved. Hosts and validators also expect every parameter to come back exactly from saved state.

Monitoring changes only what you hear. It never changes the chain's processing, and it is **never saved**: a session always reopens on Output with Level off. While a monitoring state is on, the plugin's output is that state. If you bounce from the host in that state, the bounce has it too; the UI (#25) will show that clearly.

## Listen

| Listen | What you hear |
|---|---|
| **Output (B)** | The processed output. |
| **Input (A)** | The unprocessed input, delayed by the chain's latency so it lines up with B sample for sample. |
| **Delta: clipper / limiter / dither** | That module's output minus its input, lined up with the output. This is exactly what the module removes or adds. |

The deltas add up. A + delta(clipper) + delta(limiter) + delta(dither) = B, sample for sample (the tests check this to 1e-5). A module that is off has a delta of exact silence. Every delta line runs all the time, so switching between them is clean.

## Level

| Level | What it does |
|---|---|
| **Off** | A and B as they are. |
| **Loudness match** | B is turned to A's short-term loudness (BS.1770, 3 s window), smoothed over 1 s. The match is **frozen while you listen to A**, so switching A/B never moves it. With Freeze level on, it holds on B too. Below −70 LUFS short-term it does not move. |
| **Platform preview** | A and B are each played at the gain the chosen platform would give them, from their own running integrated loudness and true peak. It answers the question "what will listeners hear?" |

Platform preview uses the playback rule from the delivery targets (`core::normalizationGainDb`, `docs/delivery-report.md`). The preview and the delivery report therefore always agree:

- **Spotify:** turns louder tracks down to −14 LUFS. It turns quiet tracks up, but only while their true peak stays at −1 dBTP or below. This is Spotify's own documented rule.
- **Apple Music:** about −16 LUFS, a third-party figure. Quiet tracks are not turned up, because Apple does not document that it does.

The preview reproduces normalization only. Encoding changes peaks too, and that check runs offline: `cirrus-cli deliver` or `cirrus-cli codec`, never on the audio thread (ADR 0003).

Gains ramp across each block, so changing modes never clicks.

## Latency

The chain's latency is constant (ADR 0002, amended): the clipper's oversampled block plus the true-peak limiter, at 492 samples at 48 kHz, whether either module is on. A module that is off is replaced by an equal delay. The host's bypass also delays by the reported latency, so a track stays in time when the plugin is bypassed.

Switching during playback loses nothing (issue #29):

- **Modules.** Each module's stand-in delay runs all the time, so it always holds the audio in flight. Switching a module off crossfades to the delay over 10 ms. Switching one on restarts the module, plays the delay until the module's output is valid, then crossfades to it.
- **Host bypass.** The chain keeps running while bypassed, so turning bypass off continues exactly where the audio is. Bypass therefore costs as much as processing.

[host-qa.md](host-qa.md) lists what CI checks and what each host is tested for.
