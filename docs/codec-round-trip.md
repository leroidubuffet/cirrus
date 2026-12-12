# Codec round trip

Most listeners hear a master through a lossy codec. Encoding can raise peaks: a file limited to −1 dBTP can decode well above it. The codec round trip (issue #22) encodes and decodes the master in memory, exactly as a streaming listener's player would. It reports what came out and returns the decoded audio aligned to the input sample for sample, so the two can be compared and subtracted for delta listening.

The code is in `codec/` (`cirrus::codec`, no JUCE). It runs offline in the CLI, and later on the plugin's worker pool (ADR 0003), never on the audio thread.

## Codecs

| Codec | Encoder | Rates | Bitrates | Delay removed |
|---|---|---|---|---|
| AAC-LC, macOS | Apple AudioToolbox | 44.1 and 48 kHz; higher rates are converted first (below) | as requested | the encoder's priming (`kAudioConverterPrimeInfo`, 2112 samples) |
| AAC-LC, Windows | Microsoft Media Foundation | 44.1 and 48 kHz | 96, 128, 160 or 192 kbps: the request is rounded down and the report says so | measured once per configuration with a calibration burst |
| Opus | libopus 1.5.2 | any; Opus runs at 48 kHz, so other rates are resampled around it | as requested, VBR, complexity 10 | the encoder's lookahead (pre-skip, 312 samples) |
| Vorbis | libvorbis 1.3.7 | 44.1 and 48 kHz; higher rates are converted first (below) | as requested, managed average bitrate | none: the decoder starts at the first sample |

Streaming AAC and Vorbis run at 44.1 or 48 kHz, and the encoders refuse higher rates at streaming bitrates. Apple, for one, converts the sample rate before encoding. So a master above 48 kHz is converted to 44.1 kHz (for multiples of 44.1) or 48 kHz, encoded, decoded and converted back, all through the zero-phase resampler. The output still lines up with the input, and `Result::codecRate` says what the codec ran at.

Mono and stereo are supported; Opus and AAC multichannel are not yet. The Xiph libraries are BSD-licensed release tarballs, pinned by SHA-256 against Xiph's published checksums (`cmake/Dependencies.cmake`). On Linux there is no system AAC encoder, so AAC reports itself unavailable.

The Windows encoder takes 16-bit input, so the master is rounded to 16 bits before encoding there. That adds noise 98 dB down, far below what the codec itself changes.

## Alignment

Every codec's decoded output is trimmed by its delay so that it lines up with the input. The resampler used for Opus is zero-phase (`codec/src/Resampler.cpp`, a Kaiser-windowed polyphase sinc, flat to 20 kHz within 0.001 dB), so it adds no delay. Tests check alignment in two ways:

- On music-like material (filtered noise plus a tone), the cross-correlation between input and decoded output peaks at a lag of exactly 0 for AAC, Opus and Vorbis at 44.1 and 48 kHz.
- On a steady 1 kHz tone, the decoded phase matches the input to within 0.015 samples and the level to within 0.09 dB.

## Example

The 20 s test program (`cirrus-cli generate program`), limited to −1.00 dBTP by `render limit-tp`, at 256 kbps on an M2 Mac:

| Codec | Decoded true peak | Result |
|---|---|---|
| AAC (AudioToolbox) | −0.21 dBTP | 0.79 dB over |
| Vorbis | −0.64 dBTP | 0.36 dB over |
| Opus | −1.07 dBTP | under |

This is why delivery needs the round trip and not just a ceiling. Apple's own guidance recommends at least 1 dB of headroom for this reason.

## Trying it

```
cirrus-cli codec master.wav --codec aac --bitrate 256
cirrus-cli codec master.wav --codec opus --ceiling -1 --decoded opus.wav --delta opus-delta.wav
cirrus-cli codec master.wav --codec vorbis --json
```

The output shows the codec, the encoder and its version, the bitrate actually used, the rate the codec ran at and the delay removed. It also shows true peak and loudness before and after, and whether the decoded true peak is over the ceiling (exit code 1 if it is). `--decoded` and `--delta` write the decoded file and decoded minus input, both aligned to the input.
