# True-peak limiting

`core::TruePeakLimiter` (issue #20) is the delivery limiter. It holds a ceiling in dBTP, the unit delivery specifications use, rather than in sample peaks. The Python reference is `reference/cirrus_ref/true_peak.py`, and the C++ classes match its golden outputs to within 1e-6.

## Design

1. **Up** through the linear-phase oversampled block: 4x at 44.1 and 48 kHz, 2x at 88.2 and 96 kHz (ADR 0001).
2. **Main limiter** (the two-stage limiter in [limiter.md](limiter.md)) at the oversampled rate. Its detector adds one halfband-interpolated point between each pair of oversampled samples. This extra 2x stage feeds the detector only, never the audio, so detection runs at 8x the base rate at 44.1 and 48 kHz, and at 352.8 kHz or more at every rate. The final ceiling is therefore held in the oversampled domain.
3. **Down** to the base rate.
4. **Measuring safety stage.** The same limiter runs at the base rate with a 1 ms lookahead, a 10 ms release and no slow stage. Its detector is the true-peak meter's own kernel ([true-peak.md](true-peak.md)) evaluated at 8x. The kernel's even phases are exactly the 4x meter's, so this detector always reads at least as high as Cirrus's BS.1770 meter. It acts only where the down conversion moved a peak back over the ceiling, which happens with dense content near Nyquist.

**Why there is a 0.002 dB margin.** The safety stage's own gain ramps can lift an interpolated point by a few parts per million: at most 6.5e-6, or 0.00006 dB, on the stress signals. It therefore aims 0.002 dB under the ceiling, so the output never reads above it.

**Latency is constant per sample rate**, whatever the lookahead setting:

| Sample rate | Latency |
|---|---|
| 44.1 kHz | 379 samples (8.6 ms) |
| 48 kHz | 402 samples (8.4 ms) |
| 96 kHz | 684 samples (7.1 ms) |

## Worst-case under-read of the detectors

An interpolating detector can miss a peak that falls between its points. For an isolated peak (the worst case; see [true-peak.md](true-peak.md) for the method) the 8x safety detector's under-read is:

| Frequency | 44.1 kHz | 48 kHz | 96 kHz |
|---|---|---|---|
| 1 kHz | 0.000 dB | 0.000 dB | 0.000 dB |
| 10 kHz | 0.034 dB | 0.029 dB | 0.007 dB |
| 15 kHz | 0.078 dB | 0.065 dB | 0.016 dB |
| 18 kHz | 0.112 dB | 0.095 dB | 0.023 dB |
| 20 kHz (19.8 kHz at 44.1) | **0.143 dB** | **0.117 dB** | **0.029 dB** |

That is the limit of an ideal 8x interpolator, 20 log₁₀ cos(π f / 8 fs), plus at most 0.007 dB for the real kernel. It is a quarter of the 4x meter's figure (0.47 dB at 48 kHz), and it is the margin by which a perfect reconstruction of content up to 20 kHz could exceed the ceiling.

## Stress results

The stress signals are in `reference/cirrus_ref/stress.py`, with a C++ equivalent in `tests/support/StressSignals.h` that the unit tests and the M1 gate share. The gate re-runs the suite on every CI build and also reports codec overs (`docs/conformance/truepeak-gate.md`). Each is 1 s of stereo, driven 6 to 25 dB over the ceiling and faded in and out over 10 ms. The fade matters because an abrupt edge is itself a full-band event that no two meters read alike. The table shows the output's true peak on Cirrus's BS.1770-5 meter, with a −1 dBTP ceiling and default settings:

| Signal | Input | 44.1 kHz | 48 kHz | 96 kHz |
|---|---|---|---|---|
| Sine 997 Hz | +6.0 dBTP | −1.029 | −1.029 | −1.029 |
| Sine 10 kHz | +6.0 | −1.029 | −1.033 | −1.029 |
| Sine 19 kHz | +6.0 | −1.031 | −1.029 | −1.029 |
| Sine 20 kHz | +6.0 | −1.037 | −1.031 | −1.029 |
| Sine 21.5 kHz | +6.0 | −4.148 | −1.032 | −1.029 |
| fs/4 pattern (+1, +1, −1, −1) | +9.0 | −1.036 | −1.036 | −1.036 |
| Square 1 kHz (naive) | +8.1 | −1.095 | −1.095 | −1.044 |
| Square 7 kHz (naive) | +9.4 | −1.456 | −1.098 | −1.385 |
| Clipped noise | +13.4 | −1.021 | −1.157 | −1.020 |
| Test program × 8 | +17.7 | −1.002 | −1.017 | −1.002 |
| Impulses | +12.0 | −1.174 | −1.174 | −1.173 |
| Chirp to 0.497 fs | +9.5 | −1.037 | −1.037 | −1.037 |
| High-frequency tone bursts | +10.3 | −1.002 | −1.088 | −1.002 |
| White noise, +12 dB RMS | +25.5 | −1.002 | −1.005 | −1.033 |

**No signal reads above the ceiling.** Python tests check every signal at 48 kHz and a selection at 44.1 and 96 kHz. They check both the 4x meter and the 8x detector, and C++ tests check the same at all three rates. The sine at 21.5 kHz comes out lower at 44.1 kHz because it lies above the block's 0.45 fs passband there.

**The safety stage is verified separately.** Fed the main stage's output pushed 0.5 dB over the ceiling, it brings every stress signal back to or under the ceiling exactly. Fed the raw stress signals, which are 6 to 25 dB over, it holds them within 0.005 dB on its own. Its role in the chain is the first case.

## What "true peak" cannot promise near Nyquist

A perfect reconstruction (band-limited interpolation, the ideal DAC) of dense full-band material can still exceed the ceiling slightly. At 48 kHz, measured with an FFT-based reconstruction, the white noise reaches −0.87 dBTP, the clipped noise −0.74 and the test program −0.83. Every other stress signal stays under. The excess comes from content within about 2 kHz of Nyquist. There, a sample stream does not determine the waveform well enough for any finite filter, so real meters and converters disagree about it: Cirrus's 4x meter reads these same outputs at −1.00 or below. Music seldom puts much energy there. If it does, set the ceiling with a margin, and check the encoded result, which is issue #22.

## Trying it

```
cirrus-cli render limit-tp in.wav out.wav
cirrus-cli measure out.wav
```

60 s of hot stereo 48 kHz noise renders in about 1.5 s on an Apple M2, including file I/O, and measures −1.00 dBTP. The sample-peak limiter alone (`render limit`) leaves the same file at +5 dBTP.
