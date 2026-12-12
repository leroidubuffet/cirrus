# Translation checks

Issue #54. A master is heard on systems that sum to mono (phones, smart speakers, club and venue rigs), on single-subwoofer systems, and sometimes on vinyl. User research found about 39% of DIY masters with an excessively wide stereo field. The translation checks measure three things on the output and report each problem with what fixes it.

The code is `core::TranslationAnalyzer` (real-time safe) and `core::translationIssues`. The chain runs the analyzer on its output for the Issues panel (#25), and `cirrus-cli deliver` adds the same checks to the delivery report. They are advice: they never fail a platform target.

## What is measured

Mid and side are M = (L + R) / 2 and S = (L − R) / 2. The mono fold-down is M played on both speakers.

| Reading | How |
|---|---|
| Mono fold-down loss | BS.1770 integrated loudness of the stereo programme minus that of the fold-down. A fold-down that cancels to silence counts as 70 LU lost. |
| Worst 3 s loss | The same with short-term loudness. It is taken at the worst moment among passages within 20 LU of the programme's loudness, and above −70 LUFS. |
| Low-end correlation | Correlation of L and R below 120 Hz, through a 4th-order Linkwitz-Riley low-pass, over the whole programme. |
| Low-end level | RMS of both channels below 120 Hz. |
| Side to mid | Side energy over mid energy, full band, in dB. |

## Thresholds

These are Cirrus criteria: no standard defines them. Each is chosen from a reference point that can be computed.

| Issue | Warning | Problem | Why there |
|---|---|---|---|
| **Level lost in mono** | more than 3.5 LU overall, or more than 6 LU over any 3 s | more than 6 LU overall | Fully decorrelated stereo loses exactly 3 LU in mono, because side and mid energy are equal. Losing more than that, with half a LU of margin, means some content is out of phase, not just wide. A 3 s passage losing 6 LU has lost three quarters of its power. |
| **Wide low end / low end out of phase** | correlation below 0.5 below 120 Hz | correlation below 0 | Below 0, the left and right bass are more out of phase than in, and they mostly cancel in mono and on one subwoofer. 0.5 marks bass that is noticeably different between sides, which also matters for vinyl cutting. Low end quieter than −50 dBFS RMS is not judged. |
| **Very wide stereo image** | side within 3 dB of mid (above −3 dB) | more side than mid (0 dB and above) | For equal-level channels, side at −3 dB is a correlation of about 0.33, and side equal to mid is a correlation of 0: fully decorrelated. More side than mid means negative correlation. |

The three overlap on purpose. A very wide master usually also loses level in mono. Each check answers a different question, though:
- **Mono loss:** how much does a mono listener lose, K-weighted and over time?
- **Low end:** is the bass mono-safe?
- **Width:** how wide is the mix overall?

## What fixes each issue

Each issue lists its remedies, as module and control ids that the Issues panel (#25) links to:

| Issue | Now (M1) | Later |
|---|---|---|
| Level lost in mono | **Listen in mono** (monitor, `mono`): hear the fold-down through the chain | Imaging: width (`imaging`/`width`, issue #36, M2) |
| Low end | Listen in mono | Imaging: mono bass (`imaging`/`mono_bass`, #36) |
| Very wide image | Listen in mono | Imaging: width (#36) |

Until Imaging arrives, the fix is usually in the mix. That's why the first remedy is to listen in mono, to find which element cancels. Listen in mono folds what is heard (Output, Input or a Delta) to (L + R) / 2 on both sides. The analyzer still measures the real stereo output.

## Tests

`tests/core/TranslationTests.cpp` uses signals whose answers are known:

| Signal | Expected |
|---|---|
| Centred mono | Loses 0 LU and raises no issue. |
| Decorrelated noise | Loses 3.0 LU (under the threshold) and is flagged as very wide. |
| Bass in anti-phase | Correlation −1, a problem; it also cancels in mono. |
| Bass a quarter cycle apart | Correlation 0, a wide-low-end warning. |
| Quiet anti-phase bass | Not judged. |
| 4 s of inverted right channel in 20 s | Caught by the worst 3 s, while the overall loss stays low. |
