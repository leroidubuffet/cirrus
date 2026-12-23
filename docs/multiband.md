# Multiband compressor

`core::MultibandCompressor` (issue #34) splits the signal with `core::Crossover`, compresses each band with its own [wideband compressor](compressor.md) and sums the bands. The Python reference is `reference/cirrus_ref/multiband.py`. The C++ classes match its golden outputs at 44.1, 48 and 96 kHz to within 4e-12, against a tolerance of 1e-6.

Two kinds of crossover share the same band magnitudes. Linkwitz-Riley IIR crossovers are minimum phase and add no latency. Linear-phase crossovers remove the phase shift at a constant latency of about 107 ms at 48 kHz. The phase is chosen in `prepare`, because it sets the latency: ADR 0002 ties it to the global phase mode, so Zero latency and Natural use the IIR crossovers and Linear the linear-phase ones.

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
- **Not phase linear.** The allpasses delay low frequencies more than high ones. With the defaults at 48 kHz the group delay is about 3.2 ms from 20 to 150 Hz, 0.5 ms at 500 Hz, 0.2 ms at 2.5 kHz and nothing measurable above 10 kHz. This is the usual price of a minimum-phase crossover, and what the linear-phase crossovers remove.

Tests check the sum against the allpass chain to within 1e-12 for one to four bands, and that a tone in one band is at least 20 dB down in the others.

## Linear-phase crossovers

`core::LinearPhaseCrossover`, which `Crossover` runs when prepared with `CrossoverPhase::linear`.

**The filters.** Each crossover is a symmetric FIR whose response is the magnitude of the LR4 low-pass, with zero phase. That response is the Butterworth section multiplied by its own time reverse, so the FIR is the autocorrelation of the section's impulse response. The section itself computes it when run over its own impulse response reversed, so a filter is designed in a time proportional to its length, quickly enough to redesign while audio plays. The band above a crossover is the input, delayed to match, minus the low-pass. Its response is one minus the LR4 low-pass magnitude, which is exactly the LR4 high-pass magnitude, because the Butterworth pair is power complementary. So the bands have the magnitudes of the minimum-phase mode, and they sum to the delayed input exactly: tests find the sum within 1e-12 of it for one to four bands.

**Length and accuracy.** The FIRs are 2D + 1 taps long and are not windowed: the impulse response has decayed far enough at the ends that tapering would only distort its body. Against the ideal response, the error is:

| Crossover | 20 Hz | 30 Hz | 40 Hz | 80 Hz and up |
|---|---|---|---|---|
| Error, 48 kHz | −68 dB | −101 dB | −127 dB | below −200 dB |

An error of −68 dB moves the 20 Hz bands by less than 0.004 dB, and the sum is exact whatever the error.

**Latency.** The FIRs run as uniformly partitioned FFT convolutions in blocks of P samples. A block is collected while the previous one is output, and its convolution is then spread over the callbacks of the next block, so that no single callback carries it (issue #92, ADR 0003). That adds 2P to the filters' own delay D. Both scale with the rate, so the latency is about the same everywhere, whatever the settings:

| Rate | D | P | Latency |
|---|---|---|---|
| 44.1 kHz | 4096 | 512 | 5120 samples (116 ms) |
| 48 kHz | 4096 | 512 | 5120 samples (107 ms) |
| 88.2, 96 kHz | 8192 | 1024 | 10240 samples (116, 107 ms) |
| 176.4, 192 kHz | 16384 | 2048 | 20480 samples (116, 107 ms) |

The output does not depend on the host's block size: renders with 64 and 4096 sample blocks are identical.

**Changing a crossover.** A new frequency is reached in steps over 20 ms, one per block: each step designs the new filters and crossfades from the old filters' output to the new across the block. With neutral bands the output stays the delayed input within 1e-6 even while both crossovers swing back and forth every 10 ms.

**Where the filters are designed.** `DesignMode::synchronous` designs them in the callback that ends the block where they change, so the output depends only on the input and the settings: offline renders, the CLI and the goldens use it. `DesignMode::background` hands the design to the shared worker pool (`WorkerPool`, ADR 0003) and keeps running the old filters until the new ones arrive, usually at the next block; the crossfade is the same. Once the designs have landed, both modes give the same output, bit for bit. In real time the worst callback at 64 samples is about 0.04 ms with the crossovers moving in every callback (docs/performance.md).

## Null behaviour

With every band neutral (ratio 1, a threshold the signal never reaches, or mix 0) the output is the input through the allpass chain with minimum-phase crossovers (the golden `multiband/neutral_96000`), and the input delayed by the latency with linear-phase ones. With one band, the multiband compressor is the wideband compressor, bit for bit.

## Aliasing

Measured with `cirrus-cli aliasing` like every module (see [metrics.md](metrics.md)), with the defaults:

| Module | 1 kHz | 5 kHz | 9 kHz |
|---|---|---|---|
| `multiband` | −130.7 dB | −145.2 dB | −151.7 dB |
| `multiband-linear` | −130.8 dB | −145.4 dB | −152.5 dB |

The figures match the wideband compressor's, since each band's compressor uses the same RMS detector.

## Other details

- A frame with a non-finite sample (NaN or infinity) is replaced by silence before the split, so it cannot stay in the filters, and is output as 0 when it comes out, after the latency.
- The bands are kept in double precision until they are summed.
- `gainReductionDb (band)` reports each band's deepest reduction in the last block, for meters.
- Long silence can leave the filters holding subnormal numbers, which are slow on some processors. The plugin processes with denormals flushed to zero; other hosts of the core should do the same.
- Cost: the 20 s stereo test programme at 48 kHz renders with three bands on an Apple M2 in 0.09 s with minimum-phase crossovers (about 220 times real time) and 0.22 s with linear-phase ones (about 90 times). In real time the convolution is spread across callbacks and the design runs on the worker pool, so the callback budget holds at 64 samples (#92).

## Trying it

```
cirrus-cli render multiband in.wav out.wav
cirrus-cli render multiband-linear in.wav out.wav
```

`render` removes the latency, so both outputs line up with the input.
