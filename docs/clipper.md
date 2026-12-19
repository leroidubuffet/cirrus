# Clipper

`core::Clipper` (issue #18) is a hard and soft clipper with first-order antiderivative antialiasing (ADAA). It runs inside the shared oversampled block (ADR 0001). The Python reference is `reference/cirrus_ref/clipper.py`; the C++ class matches its golden outputs to within 1e-6.

## Settings

| Setting | Range | Meaning |
|---|---|---|
| Ceiling | -60 to 0 dBFS | The output never exceeds it in the oversampled domain |
| Knee | 0 to 1 | 0 is a hard clip. Above 0 the curve leaves the straight line at ceiling × (1 − knee) and bends quadratically into the ceiling, with no break in slope |
| Drive | -24 to +36 dB | Gain before the shape |

## How it works

1. **Drive.**
2. **Droop compensation.** ADAA averages the shape over the line between two samples, which acts on all audio as the filter (1 + z⁻¹)/2: −0.47 dB at 20 kHz at 192 kHz. A fixed 6-tap linear-phase FIR cancels it, leaving the response flat within 0.001 dB to 20 kHz at every oversampled rate Cirrus uses. It comes before the shape, because after it its ringing would push peaks past the ceiling.
3. **Shape through ADAA** (Parker, Zavalishin and Le Bivic, DAFx 2016): y[n] = (F(x[n]) − F(x[n−1])) / (x[n] − x[n−1]), where F is the shape's antiderivative, written in closed form. When two successive samples are within 1e-6 the division is ill-conditioned, so the clipper uses the shape at their midpoint instead. A final clamp removes rounding of a few ulps.

Below the knee the clipper is a pure delay of 3 samples at the oversampled rate. Pass `Clipper::latencyOversampled` to `OversampledBlock::prepare` as the inner latency and the block reports the total exactly: 90 samples at 44.1 and 48 kHz, 83 at 88.2 and 96 kHz.

## Measured aliasing

A sine 7 dB over a −1 dBFS ceiling (amplitude 2.0) at 48 kHz, through the linear-phase 4x block. The figure is the strongest non-harmonic component between 20 Hz and 20 kHz, relative to the fundamental (Kaiser window, β 20; `reference/cirrus_ref/aliasing.py`). Lower is better.

| Sine | No oversampling | 4x, no ADAA | 4x with ADAA (hard) | 4x with ADAA (knee 0.5) |
|---|---|---|---|---|
| 1 kHz | −53.4 dB | −83.1 dB | **−102.4 dB** | −142.2 dB |
| 5 kHz | −33.4 dB | −56.3 dB | **−81.3 dB** | −104.5 dB |
| 9 kHz | −21.6 dB | −49.4 dB | **−71.7 dB** | −89.6 dB |

ADAA gains 19 to 25 dB over oversampling alone. Python tests hold the hard-clip column to these levels (−100, −80 and −70 dB) and require at least 20 dB of improvement at 5 kHz. `cirrus-cli aliasing` measures the C++ clipper the same way on every CI run and holds it to the same levels ([metrics.md](metrics.md)).

## What the clipper does not guarantee

The ceiling holds in the oversampled domain. After the block filters back down to the base rate, removing the harmonics the clipping made can raise peaks: the 9 kHz case above comes out at +0.76 dBFS. That is expected for any clipper whose harmonics extend past the base-rate Nyquist. The delivery limiter (#19), which follows the clipper and controls true peak, is what holds the final ceiling.

## Trying it

```
cirrus-cli render clip-hard in.wav out.wav
cirrus-cli render clip-soft in.wav out.wav
```

Both run the clipper at −1 dBFS inside the linear-phase block. A 60 s stereo file renders in about 0.65 s on an Apple M2.
