# Listening log: <what was compared>

Procedure: [listening.md](listening.md). Copy this file for each session and fill it in. Keep the copy wherever the iteration notes live. Listeners are named by initials unless they agreed to more.

## Session

| | |
|---|---|
| Date | <date> |
| Run by | <initials> |
| Question | <e.g. does the new release curve change the sound?> |
| A | <build label from `cirrus-cli version`, or the other chain, with its settings> |
| B | <build label, or the other chain, with its settings> |
| Test set | <manifest name and its sha256 from `shasum -a 256 set.json`, so the exact files are known> |
| Renders | <how A and B were rendered: command or host, format, loudness> |

## Listeners

| Listener | Role | Monitoring | Level | Room |
|---|---|---|---|---|
| <initials> | <mastering engineer, mix engineer, producer> | <monitors or headphones, model> | <SPL or interface setting, kept the same all session> | <treated room, home studio> |

## Results

One row per listener and track. Correct and p come from `cirrus-cli blind score key.json answers.txt`; keep each `--json` output with this log. "Prefers" asks the listener, after scoring, which of A and B they would deliver, if either.

| Track | Listener | Seed | Trials | Correct | p | Heard a difference (p < 0.05) | Prefers | What they listened for |
|---|---|---|---|---|---|---|---|---|
| <track id> | <initials> | <seed> | 16 | | | | A, B or no preference | |

## Outcome

- **Reliably told apart:** <tracks and listeners where p < 0.05, or none>
- **Preference when told apart:** <which version, by how many listeners>
- **Verdict:** <pass: not told apart, or told apart and the new version preferred; fail: told apart and the earlier version or the reference preferred>
- **Follow-ups:** <issue links>
