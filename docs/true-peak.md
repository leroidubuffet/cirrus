# How the true-peak meter works, and how wrong it can be

Engineers disagree less about the size of true-peak errors than about which meter to believe. So instead of asking you to trust it, Cirrus publishes how its meter works and how far it can misread. CI measures these figures again on every pull request and fails if the meter ever does worse than this page says.

## Method

| | |
|---|---|
| Standard | ITU-R BS.1770-5 Annex 2 |
| Oversampling | 4x at every sample rate |
| Reconstruction filter | Kaiser-windowed sinc, β = 8, 48 taps per phase (193 taps in all), linear phase |
| Reading | Highest absolute value of the input samples and of the three interpolated points between each pair of samples |
| Pre-attenuation | None (the meter works in floating point, so the optional 12.04 dB of Annex 2 is not needed) |

The filter is centred on a sample, so one of the four phases is the input itself: the meter can never read below the sample peak. Each interpolating phase has unity gain at DC to within 0.0003 dB.

BS.1770-5 lets meters oversample less at higher sample rates (2x at 96 kHz). Cirrus does not, because at 96 kHz 2x read EBU Tech 3341 cases 21 and 23 0.55 dB low, outside their tolerance (see [conformance.md](conformance.md)).

The code is `core::truePeakKernel` and `core::LoudnessMeter` (`core/include/cirrus/core/LoudnessMeter.h`); the Python reference is `reference/cirrus_ref/loudness.py`.

## Measured error

The worst case for any oversampling meter is a single peak that falls between its oversampled points, as in a transient. `cirrus-cli truepeak-error` measures exactly that: for each frequency it places the exact peak of a sinusoid (0 dBFS) at 32 positions per sample, runs the meter's own filter over it, and records the reading within a quarter period of the peak. A long steady tone would hide the error, because some of its peaks always land close to an oversampled point.

Worst under-read of an isolated peak, in dB:

| Frequency | 44.1 kHz | 48 kHz | 96 kHz |
|---|---|---|---|
| 1 kHz | −0.001 | −0.001 | −0.000 |
| 5 kHz | −0.034 | −0.029 | −0.007 |
| 10 kHz | −0.138 | −0.117 | −0.029 |
| 15 kHz | −0.314 | −0.264 | −0.066 |
| 18 kHz | −0.454 | −0.382 | −0.094 |
| 20 kHz | −0.592 | −0.473 | −0.117 |

**Over-read** is at most +0.001 dB at every frequency and rate: the meter does not report peaks that are not there.

Up to about 0.45 fs the measured under-read equals, to within 0.003 dB, the limit of an ideal 4x interpolator, 20 log₁₀ cos(π f / 4 fs), which BS.1770-5 gives in its Annex 2 attachment. In other words, the error comes from sampling the waveform at four points per sample, not from the filter. Reading more points would shrink it; a longer filter would not.

**The published figure**, which `core::truePeakMethod` returns for the UI and the delivery report and CI enforces, is that ideal limit at the top of the audio band plus 0.01 dB for the real filter:

| Sample rate | Band | Worst under-read: published | Measured |
|---|---|---|---|
| 44.1 kHz | up to 19.8 kHz (0.45 fs) | 0.564 dB | 0.557 dB |
| 48 kHz | up to 20 kHz | 0.484 dB | 0.473 dB |
| 88.2 kHz | up to 20 kHz | 0.148 dB | 0.138 dB |
| 96 kHz | up to 20 kHz | 0.127 dB | 0.117 dB |
| 192 kHz | up to 20 kHz | 0.039 dB | 0.029 dB |

## Above the audio band

Above about 0.45 fs the filter's own roll-off adds to the error: at 48 kHz an isolated peak at 22 kHz reads 0.67 dB low, at 23 kHz 2.9 dB low and at 23.5 kHz 7.6 dB low; at 44.1 kHz, 2.3 dB low at 21 kHz. Music rarely has significant energy there, but a signal that does (a square-wave synth, a clipped master) will have its true peak under-read. The figures are published so that you can judge, not hidden.

## What this means for a ceiling

A reading from this meter can be low by up to the published figure: at 48 kHz, a peak measured at −1.0 dBTP can really be as high as about −0.5 dBTP for content up to 20 kHz. That is why the delivery limiter detects peaks at 8x and adds a measuring safety stage, rather than relying on a 4x reading alone; see [true-peak-limiting.md](true-peak-limiting.md). Lossy encoding can raise peaks further, which is a separate check (#22).

## Reproducing it

```sh
cirrus-cli truepeak-error --rate 48000            # the full table, every 100 Hz
cirrus-cli truepeak-error --rate 48000 --check    # fails if worse than published
cirrus-cli truepeak-error --rate 48000 --json-out truepeak-error-48000.json
```

CTest runs `--check` at 44.1, 48 and 96 kHz. In CI, each build job also writes the result to the run summary and uploads the JSON with the conformance results (`conformance-<runner>` artifacts).

## Where Cirrus shows it

The method and the published figures appear in two places besides this page. Both use the same words, written by `core::describe (core::truePeakMethod (rate))`, at the session's or the file's sample rate.

- **The plugin:** the **i** button next to the output true peak opens a panel titled "How true peak is measured".
- **The delivery report:** the Markdown and text exports state the method under the measurements. The JSON export carries it field by field under `true_peak_method` (see [delivery-report.md](delivery-report.md)).
