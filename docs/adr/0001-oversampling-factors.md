# 0001. Oversampling factors and the shared nonlinear block

Date: 2026-12-05
Status: Accepted (block implemented 2026-12-11, issue #17)

## Context

Colour, clipper and limiter are nonlinear and alias without oversampling. Stacking a separate oversampler per module multiplies latency, filter phase error and CPU. The limiter also needs true-peak detection: ITU-R BS.1770-5 Annex 2 uses 4x at 48 kHz, which can under-read by up to 0.688 dB; 8x reduces the worst case to about 0.169 dB.

## Decision

1. Colour, clipper and limiter share one oversampled block with a single up and down conversion.
2. The block factor depends on the base sample rate:

   | Base rate | Block factor | Detector factor |
   | --- | --- | --- |
   | 44.1, 48 kHz | 4x | 8x |
   | 88.2, 96 kHz | 2x | 4x |
   | 176.4, 192 kHz and above | 1x | 2x |

3. The limiter's true-peak detector gets one extra 2x stage on top of the block factor. It is used for detection only, not for processing audio.
4. Low-latency mode uses IIR halfband filters; standard and render modes use linear-phase FIR halfbands.
5. Memoryless shapers use first-order ADAA in addition to oversampling. Stateful models (tape) rely on oversampling alone.
6. The final true-peak ceiling is applied in the oversampled domain, followed by a measuring safety stage.

## Consequences

- One latency figure for the whole nonlinear block, simpler to report and compensate.
- Imaging can move ahead of the block but no nonlinear module can leave it.
- The detector's worst-case under-read must be measured and published (issue #50).
- At 192 kHz the block runs at base rate; aliasing measurements must confirm this is acceptable.

## Alternatives considered

- Per-module oversampling: more flexible, but latency and phase error stack.
- Fixed 8x everywhere: simplest, but about 1.5 MHz processing at 192 kHz.

## Implementation (issue #17)

`core::OversampledBlock`, with the Python reference in `reference/cirrus_ref/oversampling.py`.

- **Stages.** The block is a cascade of 2x stages. Stage 1 passes up to 0.45 fs and stops from 0.55 fs (of the base rate), so nothing above 0.55 fs can fold back below 0.45 fs. Stage 2 passes up to 0.45 fs and stops from 1.45 fs.
- **Linear-phase mode** uses Kaiser-windowed FIR halfbands of 163 and 31 taps, computed in polyphase form so the zero taps cost nothing. Stopband attenuation is at least 120 dB, passband ripple under 0.00001 dB. The total delay is padded at the top rate to a whole number of base-rate samples, so the round trip is a pure delay: **89 samples at 44.1 and 48 kHz, 81 at 88.2 and 96 kHz, 0 at 176.4 kHz and above**. Tests check that the output equals the input delayed by exactly that amount, to better than −110 dB.
- **Low-latency mode** uses polyphase allpass IIR halfbands (elliptic, after Valenzuela and Constantinides, the design in Laurent de Soras's hiir), 12 and 6 coefficients, at least 120 dB of stopband attenuation. It is minimum phase, so it reports 0 latency as ADR 0002's Zero-latency mode requires; its small frequency-dependent group delay is a phase shift, not a reportable latency.
- **Cost.** Converting stereo 48 kHz audio up and back down runs at about 100 times real time on one Apple M2 core in linear-phase mode, including file I/O.
- `cirrus-cli render oversample-linear` and `oversample-iir` run the conversion with nothing inside, for measurements.
