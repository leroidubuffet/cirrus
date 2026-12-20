# Compressor

`core::Compressor` (issue #34) is the wideband compressor of the dynamics section. The Python reference is `reference/cirrus_ref/compressor.py`. The C++ class matches its golden outputs at 44.1, 48 and 96 kHz bit for bit, well inside the 1e-6 tolerance, in peak and RMS modes, with and without the sidechain filter, makeup and parallel mix.

The multiband compressor with LR4 crossovers, and the linear-phase crossovers after it, build on this class in later pull requests.

## Settings

| Setting | Range | Default |
|---|---|---|
| Threshold | −60 to 0 dB | −18 dB |
| Ratio | 1:1 to 20:1 | 2:1 |
| Knee | 0 (hard) to 24 dB, centred on the threshold | 6 dB |
| Attack | 0.1 to 300 ms | 30 ms |
| Release | 5 to 5000 ms | 200 ms |
| Adaptive | 0 to 1 | 1 |
| Makeup | −12 to +24 dB | 0 dB |
| Mix | 0 (dry) to 1 (fully compressed) | 1 |
| Sidechain high-pass | off, or 20 to 500 Hz | off |
| Detector | peak, or RMS with a 1 to 100 ms window | RMS, 5 ms |

Out-of-range values are clamped. Changes to makeup and mix ramp linearly over 20 ms; the detectors smooth changes to everything else, so no setting steps the gain.

## How it works

A feed-forward design with the gain computer and the smoothing in the log domain, after Giannoulis, Massberg and Reiss, "Digital Dynamic Range Compressor Design: A Tutorial and Analysis" (JAES, 2012). For each frame:

1. **Sidechain.** Each channel goes through the high-pass filter if it is on: a second-order Butterworth, so the detector ignores bass that would otherwise make the whole mix pump.
2. **Level.** In RMS mode each channel's mean square follows the signal through a one-pole average, and the level is that of the loudest channel. It is calibrated so that a sine reads its peak level, so a threshold means the same in both modes. In peak mode the level is the largest absolute sample. Either way the channels are linked, so the stereo image never shifts.
3. **Gain computer.** The reduction the static curve asks for, in dB. Below the knee it is 0; above it, (1 − 1/ratio) times the excess over the threshold; inside the knee, a quadratic that joins the two without a corner. Writing the curve as a reduction makes a ratio of 1, or any level under the knee, give exactly 0.
4. **Fast detector.** Follows the reduction with the attack time while it rises and the release time while it falls: a branching one-pole, in dB.
5. **Slow detector.** The same with a 300 ms attack and four times the release.
6. **Gain.** The reduction is the larger of the fast detector and the slow one scaled by Adaptive; the gain is the makeup minus that reduction. Mix blends the dry and compressed signals, which are in phase because the compressor has no latency.

## Adaptive release

A short peak barely charges the slow detector, so the release time alone sets the recovery. Sustained compression charges it, and after the peak the reduction then falls at the slower rate: fast recovery after isolated transients, and no pumping on dense material.

Measured at 48 kHz with a −24 dB threshold, 4:1, 5 ms attack, 100 ms release and the peak detector, recovery from 13.5 dB of reduction to under 1 dB takes:

| Compression | Adaptive 1 | Adaptive 0 |
|---|---|---|
| A 10 ms peak | 246 ms | 246 ms |
| 3 s of sustained compression | 1.04 s | 260 ms |

## Null behaviour

A ratio of 1, a threshold the signal never reaches, or a mix of 0 return the input bit for bit, with or without the sidechain filter. Tests check this in Python and C++ on the test programme, so the compressor can sit in the chain switched to neutral without touching the audio.

## Aliasing

The compressor runs at the base rate, outside the oversampled block: ADR 0001 puts only colour, clipper and limiter in it. A compressor's gain moves slowly next to the audio, so what it adds is modulation sidebands rather than the harmonics a clipper makes. They are measured with `cirrus-cli aliasing` like the other modules (see [metrics.md](metrics.md)):

| Module | 1 kHz | 5 kHz | 9 kHz |
|---|---|---|---|
| `compress` (defaults, 5 ms RMS detector) | −129.9 dB | −144.1 dB | −152.4 dB |
| `compress-peak` (defaults, peak detector) | −83.7 dB | −83.8 dB | −96.8 dB |
| `compress-fast` (−30 dB, 8:1, no knee, 1 ms attack, 50 ms release, peak detector) | −59.7 dB | −59.6 dB | −68.2 dB |

**Why RMS is the default.** A peak detector at the base rate sees the largest sample of a sine drift as the sine slides past the sample grid. It turns that drift into slow gain modulation, so the sidebands sit near −84 dB whatever the attack and release, the same mechanism that puts the sample-peak limiter at −78 dB. Smoothing the gain does not help, because the modulation is slow. An RMS detector does not depend on where the samples fall, and the 5 ms window lowers the figure by 46 dB. The fast setting shows what fast, hard compression costs with a peak detector: the gain follows the waveform within each cycle.

**The peak detector on a sine.** With the branching detector, peak mode follows the waveform down through each zero crossing, so on a sine it settles 0.8 to 1.2 dB short of the static curve (at 10 ms attack and 100 ms release). On signals whose level does not swing within a cycle it meets the curve exactly, and in RMS mode a sine meets it within 0.05 dB.

## Other details

- No lookahead and no latency.
- A frame with a non-finite sample (NaN or infinity) is output as 0, and the detectors and filters stay where they were, so it cannot upset the gain.
- Detector values that decay below 1e-9 dB, and mean squares below 1e-30, are set to 0, so the detectors never reach subnormal numbers, which are slow on some processors.
- `gainReductionDb()` reports the deepest reduction in the last block, for meters.
- Cost: the 20 s stereo test programme at 48 kHz renders in 0.03 s on an Apple M2, about 700 times real time.

## Trying it

```
cirrus-cli render compress in.wav out.wav
```

This runs the defaults. `compress-peak` and `compress-fast` run the other two configurations in the aliasing table.
