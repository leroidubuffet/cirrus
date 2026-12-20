# Equalizer

`core::Equalizer` (issue #32) is the corrective EQ: up to eight bands, each placed on both channels, one of them, the mid or the side. The Python reference is `reference/cirrus_ref/eq.py`. The C++ class matches its golden outputs at 44.1, 48 and 96 kHz to within 6e-8, against a tolerance of 1e-6.

This pull request brings the zero-latency EQ. Linear phase, with partitioned FIR filters and crossfaded redesign, follows in the next one.

## Settings

Each of the eight bands has:

| Setting | Range | Default |
|---|---|---|
| On | on or off | off |
| Kind | bell, low shelf, high shelf, low-pass, high-pass | bell |
| Frequency | 20 Hz to 20 kHz (and at most 0.49 times the sample rate) | 1 kHz |
| Gain | −24 to +24 dB (bells and shelves) | 0 dB |
| Q | 0.1 to 18 | 0.71 |
| Placement | stereo, left, right, mid, side | stereo |

The pass filters fall at 12 dB per octave, with Q setting their resonance. Bands run in order.

## Matched filters

The usual way to turn an analogue filter into a digital one, the bilinear transform, squeezes the whole analogue frequency axis below Nyquist. A bell or a low-pass high up therefore comes out narrower and lower than asked for: "cramping", which at 44.1 kHz is plain above about 8 kHz.

Bells and pass filters here are instead matched to their analogue prototypes after Martin Vicanek, "Matched Second Order Digital Filters" (2016):

1. **Poles.** The analogue poles are mapped by impulse invariance, which keeps their frequency and damping exactly.
2. **Zeros.** The numerator is solved so that the digital magnitude equals the analogue one at DC, at Nyquist and at the centre frequency (at a quarter of the sample rate for centres above it, where the match would be ill-conditioned). The high-pass keeps its double zero at DC and matches its gain at the centre.
3. **Cuts.** A bell cut is exactly the reciprocal of the boost of the same size, so it is designed as the matched boost, inverted. A deep, narrow cut keeps its notch that way, which matching the cut directly cannot do.

Against the analogue curve, the worst error from 20 Hz to 20 kHz at 44.1 kHz:

| Band | Frequency | Gain | Q | Matched | Bilinear |
|---|---|---|---|---|---|
| Bell | 1 kHz | +6 dB | 1.0 | 0.01 dB | 0.02 dB |
| Bell | 8 kHz | +4 dB | 1.0 | 0.22 dB | 0.87 dB |
| Bell | 12 kHz | +6 dB | 0.7 | 0.52 dB | 3.45 dB |
| Bell | 16 kHz | −8 dB | 2.0 | 1.05 dB | 4.62 dB |
| Bell | 18 kHz | +4 dB | 0.5 | 0.17 dB | 1.96 dB |
| Low-pass | 15 kHz | | 0.71 | 0.85 dB | 16.72 dB |
| Low-pass | 19 kHz | | 2.0 | 1.06 dB | 8.68 dB |

What error remains near Nyquist is what any second-order section must leave: the analogue curve goes on past Nyquist, and the digital one cannot. Over 3,500 combinations of rate, frequency, gain and Q, the matched bell is never worse than the bilinear one by more than 0.02 dB, and every section of every kind is stable and minimum phase.

**Shelves are bilinear.** Matching could not follow a shelf whose numerator resonates (high Q) or whose poles lie past Nyquist (strong shelves high up): it gave errors of tens of dB, and some designs were unstable. Shelves therefore use the cookbook's bilinear design, prewarped at the centre frequency. It is always stable, reaches the full shelf gain at Nyquist, and only its transition is compressed near Nyquist.

## Mid and side

A band placed on the mid or side converts the pair to m = (l + r) / 2 and s = (l − r) / 2, filters one of them and converts back, so it changes only its part: tests find the other part untouched to within float rounding. With one channel, left and mid filter it and right and side do nothing.

## Changes while playing

Frequency, gain and Q glide over 20 ms, frequency and Q on a log scale, with the filters redesigned every 32 samples. Turning a bell or shelf on or off glides its gain from or to 0 dB. A test swings a bell between +12 and −12 dB every 10 ms on a tone and finds no step larger than the tone's own. Sending the same settings again leaves a glide under way alone. Changing a band's kind or placement, or switching a pass filter on or off, takes effect at once.

## Null behaviour

A band that is off, or a bell or shelf at 0 dB, is skipped, so a neutral EQ returns its input bit for bit. A bell glided to 0 dB drops out exactly once the glide ends.

## Other details

- No latency.
- The bands run in double precision; the output is rounded to float once.
- A frame with a non-finite sample (NaN or infinity) is replaced by silence, so it cannot stay in the filters, and is output as 0.
- The output does not depend on the host's block size: renders with 37 and 512 sample blocks are identical.
- Cost: the 20 s stereo test programme at 48 kHz renders through the `eq` curve below in 0.05 s on an Apple M2, about 400 times real time.

## Trying it

```
cirrus-cli render eq in.wav out.wav
```

This runs a gentle mastering curve: high-pass at 25 Hz, low shelf +1 dB at 100 Hz on the mid, bell −1.5 dB at 300 Hz, bell +1 dB at 4 kHz on the side, high shelf +2 dB at 12 kHz.
