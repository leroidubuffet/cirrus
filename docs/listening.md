# Blind listening tests

The plan makes ears a release gate: a module is done only when it passes a blind, loudness-matched listening review, and the beta panel (#27) compares Cirrus with the chains they already trust. `cirrus-cli blind` prepares and scores those comparisons as ABX tests. It works on files, offline, so a listener can use any player or DAW, and the person running the test never needs to be in the room.

## The test set

Module reviews use a fixed set of 15 to 20 masters, so results from different builds and listeners can be compared. You choose the tracks; the repository holds only the format and the checker, never the audio, because each track is licensed on its own terms.

The set is described by a manifest, a JSON file kept next to the audio. [`tools/listening/test-set.example.json`](../tools/listening/test-set.example.json) has a slot for each kind of material the set must cover; replace each slot's title, artist and licence with a real track, or add your own. Each track records:
- its file, sample rate and channels;
- its categories;
- what to listen for;
- the excerpt that tests use;
- its licence;
- a sha256 of the file.

The categories, and what each one exposes:

| Category | Material | What it shows |
|---|---|---|
| `transients` | sharp drums and percussion | smeared attacks, limiter pumping |
| `low-end` | sub bass, kick and bass together | bass distortion, gain pulled by the low end |
| `high-frequency` | sibilant vocals, cymbals, bright synths | aliasing, harshness, inter-sample peaks |
| `sparse` | solo voice, piano or acoustic | noise, pumping and colour, which dense mixes hide |
| `dense` | loud, dense mixes | what the last dB of loudness costs |
| `stereo` | wide or phase-heavy mixes | image changes, mono problems |
| `dynamic` | wide loudness range | level riding over long spans |
| `torture` | pre-clipped masters, inter-sample overs, near-Nyquist content | where processors break |

`tools/listening/check_set.py` checks that the set is complete:
- it has 15 to 20 tracks;
- every category is covered;
- at least 3 tracks are torture material;
- at least one track is at 44.1 kHz and one at 88.2 kHz or higher.

With `--audio DIR` it also checks every file: present, a WAV of the stated rate and channels, long enough for its excerpt, and unchanged since its hash was recorded. It refuses an audio folder inside any git working tree, so licensed audio cannot end up committed by accident.

```sh
python3 tools/listening/check_set.py ~/cirrus-set/set.json --draft            # while assembling it
python3 tools/listening/check_set.py ~/cirrus-set/set.json --audio ~/cirrus-set --write-hashes
python3 tools/listening/check_set.py ~/cirrus-set/set.json --audio ~/cirrus-set
```

Render every track with A and B into two folders, each file named after its track id, and the checker prints a `blind make` command per track at its excerpt:

```sh
python3 tools/listening/check_set.py ~/cirrus-set/set.json --blind-commands renders/a renders/b tests
```

## What to compare

Any two renders of the same material at the same sample rate and channel count:

| Question | A | B |
|---|---|---|
| Does a change alter the sound? | a render from the earlier build | the same render from the new build |
| Is Cirrus as transparent as the engineer's chain? | Cirrus, at the destination's loudness | the engineer's usual limiter, set for the same loudness |
| Does the offline bounce sound like playback? | an offline bounce | a realtime recording from the same start ([host-qa.md](host-qa.md), test 2) |

Render both with `cirrus-cli render` or a host bounce, aligned to the same start. Use 32-bit float so neither side carries dither the other lacks.

## Running a test

```sh
cirrus-cli blind make cirrus.wav usual.wav test-01 --start 45 --seconds 20
```

This cuts the same 20-second excerpt from both files, starting at 0:45, with 20 ms fades at the cut so the edges do not click. Then:

- **Loudness matching:** it measures both excerpts with Cirrus's BS.1770-5 meter and turns the louder one down until they read the same. It never turns the quieter one up, so matching cannot clip.
- **Trials:** it writes 16 trials by default (`--trials N`, at most 99). For each one, X is A or B with equal chance.

It writes two things:

| Path | For | Contents |
|---|---|---|
| `test-01/listener/` | the listener | `A.wav`, `B.wav`, `X01.wav` to `X16.wav`, and `answers.txt` |
| `test-01/key.json` | you only | which file each X is, the gains applied, the loudness before and after, the seed |

Send the listener folder. The listener plays A, B and each X as often as they like and writes A or B next to each trial in `answers.txt`. The file names say nothing about the answers. Each X is a byte-for-byte copy of A or B, so nothing but the sound can give it away.

When the answers come back:

```sh
cirrus-cli blind score test-01/key.json answers.txt
```

It counts the correct answers and prints p, the chance of scoring at least that well by guessing. `--json` prints the same as JSON.

`--seed N` makes the order reproducible; the key records the seed used. The generator is `std::mt19937_64`, whose sequence the C++ standard fixes, so a seed gives the same test on every platform.

## Reading the result

The listener heard a difference when p is below 0.05:

| Trials | Correct answers needed | p at that score |
|---|---|---|
| 10 | 9 | 0.011 |
| 12 | 10 | 0.019 |
| 16 | 12 | 0.038 |
| 20 | 15 | 0.021 |
| 24 | 17 | 0.032 |
| 32 | 22 | 0.025 |

A score that does not reach the threshold means no difference was **reliably** heard in this test, not that there is none. Small differences need more trials, and several listeners.

For a change that should be inaudible, such as a refactor or an optimization, the null test in CI is the real proof. ABX then confirms that what is left is inaudible.

What counts as a pass for a module:
- the module is not reliably told apart from the earlier build, or from the reference chain, on the fixed test set;
- or, when it is, the panel prefers it.

Record each session in a copy of [listening-log-template.md](listening-log-template.md): what was compared, the builds and the exact test set, each listener's monitoring, and for every track and listener the score, p and preference. Keep the `blind score --json` output with it. Beta testers can add their results to the session report's free-text fields.
