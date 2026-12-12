# Issues panel

Issue #25. The plugin checks the master against the chosen destination while the music plays. The code is `delivery::liveIssues` (`delivery/include/cirrus/delivery/LiveIssues.h`). It uses the same targets as the file report (`docs/delivery-report.md`), so the panel and the report quote the same limits from the same sources.

## What the panel can and cannot check

The panel measures the plugin's output since the meters were reset:
- integrated loudness;
- true peak;
- the translation readings (`docs/translation-checks.md`).

It cannot run a codec round trip in real time. That stays in the file report: `cirrus-cli deliver master.wav --target spotify`.

## Issues

| Id | Severity | When | Fix links to |
|---|---|---|---|
| `true_peak` | Problem | The output's true peak is above the destination's limit. Spotify's limit is −2 dBTP for masters louder than −14 LUFS, otherwise −1 dBTP. | Limiter ceiling; Turn the limiter on, when it is off |
| `ceiling_above_limit` | Warning | Nothing has gone over yet, but the limiter is off or its ceiling is above the limit. | Same |
| `too_loud` | Problem | Integrated loudness is above a destination's maximum. Only Atmos has one, and the plugin does not offer Atmos. | Clipper drive; Limiter ceiling |
| `turned_down` | Info | The platform will turn the master down by more than 0.5 dB. | Platform preview |
| `quieter_than_others` | Info | The platform will play it more than 0.5 dB below its reference level. This happens because the platform does not raise quiet tracks (Apple Music), or raises them only as far as their peaks allow (Spotify). | Platform preview; Clipper drive |
| `mono_fold_down`, `low_end_phase`, `stereo_width` | As in `docs/translation-checks.md` | After 10 s of audio, so the checks have enough to judge | Listen in mono; Imaging (M2) |

**Why 0.5 dB.** Level differences smaller than that are hard to hear, and normalization figures are rounded to that order. Smaller changes would only add noise to the panel.

**Why info is not a warning.** Being turned down is not a fault. It is what the research found users most often misunderstand. The panel states it plainly and offers the preview, so users can hear what listeners will hear.

## Order

Issues are listed problems first, then warnings, then info.

## Tests

- `tests/delivery/LiveIssuesTests.cpp` tests each issue and its threshold. That includes Spotify's own example: a −20 LUFS track at −5 dBTP is raised only to −16 LUFS, which leaves it 2 dB quieter than other music.
- `tests/plugin/EditorTests.cpp` checks that every remedy any issue can carry has its control in the editor.
