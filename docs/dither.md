# Dither

`core::Dither` (issue #21) reduces the word length for 16- and 24-bit delivery, with TPDF dither and optional noise shaping. The Python reference is `reference/cirrus_ref/dither.py`. The C++ class reproduces it bit for bit, including the random numbers, on four golden files.

## When it applies

| Output | Dither |
|---|---|
| 16-bit PCM | Yes |
| 24-bit PCM | Yes |
| 32-bit float | **Off**: float keeps every bit |
| AAC, Opus, Vorbis | **Off**: the encoders take float input, so dither would only add noise for them to code. Apple's guidance for AAC delivery says the same. |

`core::ditherApplies(format)` makes this decision, and for float and lossy formats the processor leaves the audio bit for bit unchanged. Tests check both.

## TPDF

Each sample gets the sum of two independent uniform values of ±0.5 LSB, a triangular distribution over ±1 LSB, and is then rounded to the nearest step. Lipshitz, Wannamaker and Vanderkooy ("Quantization and Dither: A Theoretical Survey", JAES 1992) showed that this makes the mean and the power of the total error independent of the signal. There is no distortion, and the noise does not change with the music. The cost is a total error power of 1/4 LSB², of which 1/6 comes from the dither and 1/12 from the rounding.

The tests check:

- The dither's histogram is triangular, with variance 1/6 LSB².
- The error's mean is 0 and its variance is 0.25 LSB² at every input level tried, from 0 to 0.9 LSB of offset.
- A 1 kHz tone at −100 dBFS, which is below one 16-bit LSB, survives at −100.0 dB with no harmonics. Without dither, rounding turns it into silence, and a tone at 3 LSB gains harmonics more than 20 dB above the dithered noise.
- Every output sample lies on the 16- or 24-bit grid and in range.

## Noise shaping

Noise shaping is optional and works by error feedback. The noise is filtered by 1 − Σ hₖ z⁻ᵏ:

- **At 44.1 and 48 kHz**, the filter is the 5-tap "minimally audible" design of Lipshitz, Vanderkooy and Wannamaker (JAES 39(11), 1991): h = 2.033, −2.165, 1.959, −1.590, 0.6149. It lowers the noise by about 16 dB below 3 kHz, with a 27 dB dip near 4 kHz where hearing is most sensitive, and moves it to 15 to 20 kHz (+19 dB at 20 kHz). Total noise power rises by 12.2 dB, but where the ear is least sensitive.
- **At 88.2 kHz and above**, the filter is (1 − z⁻¹)², which moves the noise above the audio band.

Measured on 16-bit output at 44.1 kHz, the noise between 1 and 5 kHz is 17.5 dB lower than with flat TPDF. The output is clamped to the format's range only after the error has been taken, so clipping cannot make the feedback run away. A test drives it with clipped input and checks that it settles.

## Trying it

```
cirrus-cli render limit-tp in.wav out.wav --format pcm16 --noise-shaping
cirrus-cli render chain in.wav out.wav --format pcm24
```

`--format` is `float32` (the default, no dither), `pcm24` or `pcm16`. For integer formats, `render` dithers after the module and writes a PCM WAV file. A −100 dBFS sine written as 16-bit with noise shaping keeps its tone at −100.0 dB, with noise at about −162 dB per bin between 1 and 5 kHz.
