# Delivery report and platform targets

The delivery report (issue #23) answers one question per platform: will this master go out as intended? It measures the master (BS.1770 loudness, true peak, format). It then encodes it with the codecs the platform streams, decodes it, and checks the decoded audio for clipping. The result is pass or fail per platform, with the reason for each verdict.

The code is in `delivery/` (`cirrus::delivery`, no JUCE). The CLI runs it today, and the UI (#25) will show the same report.

## Where every figure comes from

Each check carries a basis, printed next to it in every export:

| Basis | Meaning |
|---|---|
| **official** | The platform's own published documentation says it. |
| **third-party** | Others measured or reported it; the platform does not publish it. |
| **Cirrus criterion** | The platform publishes the facts (which codec, which bitrate), and the pass or fail rule is Cirrus's own. |

Sources were read on 2026-12-12. When a platform changes a figure, update `delivery/src/Targets.cpp` and this page together, and record the date.

### Spotify

From Spotify for Artists, [Loudness normalization on Spotify](https://support.spotify.com/us/artists/article/loudness-normalization/) (no page date):

- Playback is normalized to -14 dB LUFS "according to the ITU 1770 standard". Premium listeners can choose Loud (-11 LUFS) or Quiet (-19 LUFS) instead.
- "Keep it below -1dB TP (True Peak) max". This is given as best for the lossy formats, Ogg/Vorbis and AAC.
- "If your master is louder than -14dB integrated LUFS, keep True Peak below -2dB".
- Quiet tracks are raised, leaving 1 dB of headroom for lossy encodings. The page's example: a track at -20 LUFS with a true peak of -5 dBFS is raised only to -16 LUFS.

From Spotify, [Audio quality](https://support.spotify.com/us/article/audio-quality/): the app's Very high quality is about 320 kbit/s, and the web player streams AAC at 256 kbit/s on Premium.

| Check | Limit | Basis |
|---|---|---|
| True peak | ≤ -1 dBTP, or ≤ -2 dBTP if louder than -14 LUFS | official |
| Vorbis 320 kbit/s and AAC 256 kbit/s encodes | decoded true peak ≤ 0 dBTP | Cirrus criterion |
| Playback level | -14 LUFS, quiet tracks raised up to -1 dBTP | official, informative |

### Apple Music (stereo)

From [Apple Digital Masters](https://www.apple.com/apple-music/apple-digital-masters/docs/apple-digital-masters.pdf), "Loudness, Dynamic Range, and Clipping":

- Playback oversampling "at four times the original sample rate" can clip a master at 0 dBFS. "Our recommendation is to leave at least 1 dB of headroom in order to avoid such clipping." That 4x oversampling is the BS.1770 true-peak method, so the report applies it as a -1 dBTP ceiling.
- Apple's tools encode to 256 kbps AAC and check the encode for clipping (afclip).
- Sound Check is described but given no level. Apple says Sound Check "first determines the loudness of a track and then stores that information in the file's metadata".

From the [Apple Video and Audio Asset Guide](https://help.apple.com/itc/videoaudioassetguide/en.lproj/static.html) 5.3.19 (September 2026), Apple Digital Masters: "Audio must be delivered at 24-bit resolution". Apple Music also takes 16-bit files, without the Apple Digital Masters badge.

| Check | Limit | Basis |
|---|---|---|
| True peak | ≤ -1 dBTP | official |
| Word length | 24-bit PCM; anything else is flagged, not failed | official |
| AAC 256 kbit/s encode | decoded true peak ≤ 0 dBTP | official |
| Playback level | about -16 LUFS | **third-party**, informative |

Apple publishes no loudness target for stereo music. The -16 LUFS Sound Check reference is widely measured (for example [Production Expert](https://www.production-expert.com/production-expert-1/apple-choose-16lufs-loudness-level-for-apple-music-heres-why)) but not documented by Apple. Measurements also disagree on whether Sound Check raises quiet tracks, so the report does not raise them and says so. The plugin's platform playback preview follows the same rule (`core::normalizationGainDb`).

### Apple Music, Dolby Atmos

From the [Apple Video and Audio Asset Guide](https://help.apple.com/itc/videoaudioassetguide/en.lproj/static.html) 5.3.19 (September 2026), Dolby Atmos music deliverables:

- "The integrated loudness value must not exceed -18 LKFS, measured per ITU-R BS. 1770-4."
- "True-peak level must not exceed -1 dB TP, measured per ITU-R BS. 1770-4."
- "All audio must be 24-bit linear pulse code modulation (LPCM) audio at 48 kHz or 96 kHz", delivered as a BWF ADM file.
- Atmos mixes must come from multitracks or stems, not from a stereo master.

| Check | Limit | Basis |
|---|---|---|
| Integrated loudness | ≤ -18 LUFS | official |
| True peak | ≤ -1 dBTP | official |
| Sample rate | 48 or 96 kHz | official |
| Word length | 24-bit PCM | official |
| Channels | more than 2 | Cirrus criterion |

Cirrus measures with BS.1770-5. For these channel layouts its loudness and true peak are the same as BS.1770-4's. Cirrus reads channel-based WAV files, not ADM. Measure a channel-based render of the Atmos mix and pass the BS.1770 weights with `--weights`, for example `1,1,1,0,1.41,1.41` for 5.1 with the LFE excluded.

## Codec checks

The report encodes and decodes in memory with the round trip from #22 (`docs/codec-round-trip.md`). It runs each codec and bitrate once and shares the result between targets. The check fails if the decoded true peak goes over 0 dBTP, which means the listener's decoder clips. The detail line says how far the encode moved the peak.

Two caveats:
- **Apple's AAC encode:** Apple converts the sample rate in 32-bit float before encoding. Cirrus encodes at the master's own rate with the system AAC encoder, so the result is close to Apple's but not identical.
- **Windows:** Media Foundation's AAC encoder stops at 192 kbit/s. The detail line says when a check ran at a lower bitrate than the platform's.

## Using it

```
cirrus-cli deliver master.wav
cirrus-cli deliver master.wav --target spotify,apple-music --markdown-out report.md --json-out report.json
cirrus-cli deliver atmos-7.1.4.wav --target apple-atmos --weights 1,1,1,0,1.41,1.41,1.41,1.41,1,1,1,1
```

- **Targets:** without `--target`, the report covers every target that fits the file, so Atmos is included only for files with more than two channels.
- **Exit code:** 1 if any target fails.
- **Speed:** `--no-codecs` skips the encodes, which take a few seconds per minute of audio.
- **Export:** the Markdown export lists its sources at the end. The JSON export carries the same checks with `basis`, `source` and `url` fields.
- **True-peak method:** every report says how its true peak was measured and how far that reading can be off at the file's sample rate. The JSON has it under `true_peak_method`: oversampling, filter, taps, band, `max_under_read_db` and `max_over_read_db`. The Markdown and text exports say it in a sentence. See [true-peak.md](true-peak.md).

Example: the 20 s test program limited to -1.00 dBTP reads -8.68 LUFS.
- **Spotify: fail.** The master is louder than -14 LUFS, so Spotify's ceiling is -2 dBTP.
- **Apple Music: pass.** The word length is flagged, because the file is 32-bit float.
- **Codecs:** the AAC encode reaches -0.21 dBTP, which is under 0 dBTP, so it does not clip.
