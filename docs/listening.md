# Blind listening tests

The plan makes ears a release gate: a module is done only when it passes a blind, loudness-matched listening review, and the beta panel (#27) compares Cirrus with the chains they already trust. `cirrus-cli blind` prepares and scores those comparisons as ABX tests. It works on files, offline, so a listener can use any player or DAW, and the person running the test never needs to be in the room.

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

Record each test with the builds, the material and the result in the iteration notes. Beta testers can add theirs to the session report's free-text fields.
