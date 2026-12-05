# 0001. Oversampling factors and the shared nonlinear block

Date: 2026-12-05
Status: Proposed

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
