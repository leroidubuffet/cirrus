# Multiband compressor

`core::MultibandCompressor` (issue #34) splits the signal with `core::Crossover`, compresses each band with its own [wideband compressor](compressor.md) and sums the bands. The Python reference is `reference/cirrus_ref/multiband.py`. The C++ classes match its golden outputs at 44.1, 48 and 96 kHz to within 4e-12, against a tolerance of 1e-6.

This pull request brings the Linkwitz-Riley crossovers, which are minimum phase and add no latency. Linear-phase crossovers, for when the phase shift must go, follow in the next one.

## Settings

| Setting | Range | Default |
|---|---|---|
| Bands | 1 to 4 | 3 |
| Crossovers | 20 Hz to 20 kHz (and at most 0.45 times the sample rate), each at least a third of an octave above the one below | 150 Hz, 2.5 kHz (8 kHz when a fourth band is on) |
| Per band | every setting of the [wideband compressor](compressor.md) | the wideband defaults, with a 20 ms RMS window in the lowest band |

The lowest band gets a longer RMS window because a 5 ms window would follow the bass waveform itself and modulate it. Crossover changes glide over 20 ms on a log scale, with the filters redesigned every 32 samples; a test swings both crossovers across a 1 kHz tone every 10 ms, and no sample-to-sample step of the output exceeds 0.08, against the tone's own 0.065. Changing the number of bands clears the filters.

## The crossovers

Each crossover is a fourth-order Linkwitz-Riley pair: two second-order Butterworth low-pass sections for the band below, two high-pass sections for the band above. The two sides are each −6 dB at the crossover, fall at 24 dB per octave and are in phase, and their sum is exactly the second-order allpass at the same frequency.

With more than two bands the signal is split from the bottom: the lowest band is taken off, then the next from what remains, and so on. Each band below the top then goes through the allpass of every crossover above it. That gives every band the same phase, so the bands sum to the input through a chain of allpasses:

- **Flat.** The magnitude of the sum is flat within 1e-6 dB from DC to Nyquist, measured on the impulse response with three crossovers.
- **Not phase linear.** The allpasses delay low frequencies more than high ones. With the defaults at 48 kHz the group delay is about 3.2 ms from 20 to 150 Hz, 0.5 ms at 500 Hz, 0.2 ms at 2.5 kHz and nothing measurable above 10 kHz. This is the usual price of a minimum-phase crossover, and the reason linear-phase crossovers come next.

Tests check the sum against the allpass chain to within 1e-12 for one to four bands, and that a tone in one band is at least 20 dB down in the others.

## Null behaviour

With every band neutral (ratio 1, a threshold the signal never reaches, or mix 0) the output is the input through the allpass chain, not the input itself; the golden `multiband/neutral_96000` and a C++ test check that. With one band, the multiband compressor is the wideband compressor, bit for bit.

## Aliasing

Measured with `cirrus-cli aliasing` like every module (see [metrics.md](metrics.md)), with the defaults:

| Module | 1 kHz | 5 kHz | 9 kHz |
|---|---|---|---|
| `multiband` | −130.7 dB | −145.2 dB | −151.7 dB |

The figures match the wideband compressor's, since each band's compressor uses the same RMS detector.

## Other details

- A frame with a non-finite sample (NaN or infinity) is replaced by silence before the split, so it cannot stay in the filters, and is output as 0.
- The bands are kept in double precision until they are summed.
- `gainReductionDb (band)` reports each band's deepest reduction in the last block, for meters.
- Long silence can leave the filters holding subnormal numbers, which are slow on some processors. The plugin processes with denormals flushed to zero; other hosts of the core should do the same.
- Cost: the 20 s stereo test programme at 48 kHz renders in 0.09 s with three bands on an Apple M2, about 220 times real time.

## Trying it

```
cirrus-cli render multiband in.wav out.wav
```
