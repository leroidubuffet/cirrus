# Host QA

Two complaints come up again and again about plugins on the master bus: hosts that play the track out of time, and offline bounces that differ from what was heard (user research, rank 6). Issues #29 and #53 make both part of the M1 gate. Cirrus proves everything it can on its own in CI; a person checks the rest in each host, with the procedure below, and records the results for every release in [qa/](qa/).

## What CI already proves

`tests/plugin/LatencyTests.cpp` drives the plugin's processor directly, as a host does, at 44.1, 48, 88.2, 96, 176.4 and 192 kHz:

- **The reported latency is the delay.** A pulse comes out exactly `getLatencySamples()` later, at full size, in every configuration: defaults, limiter off, clipper on, shortest and longest lookahead, 16-bit and 24-bit output.
- **The latency never changes.** It is the same for every setting and for blocks of 32 to 2048 samples, so hosts never need to recompensate (ADR 0002).
- **Switching during playback loses nothing.** Modules, lookahead and output format change while pulses play, in blocks of 1 to 256 samples. Every pulse arrives on time and whole, with nothing dropped and nothing replayed.
- **Host bypass is seamless both ways.** Bypassing keeps the same delay. The chain keeps running underneath, so turning bypass off continues exactly where the audio is.
- **Offline equals realtime.** Renders in offline mode, in realtime mode, in fixed blocks and in random blocks are bit-identical. Cirrus has no offline-only path.

So a host test that fails points at the host, the format wrapper, or how the host was set up.

### Expected latency

| Sample rate | Reported latency |
|---|---|
| 44.1 kHz | 469 samples (10.6 ms) |
| 48 kHz | 492 samples (10.3 ms) |
| 88.2 kHz | 720 samples (8.2 ms) |
| 96 kHz | 767 samples (8.0 ms) |
| 176.4 kHz | 1095 samples (6.2 ms) |
| 192 kHz | 1189 samples (6.2 ms) |

## The matrix

Hosts: Logic Pro (AU), Pro Tools (AAX, once it exists; until then, note it as not tested), Ableton Live (VST3 and AU), Cubase (VST3), REAPER (VST3, AU and CLAP), FL Studio (VST3). Rates: 44.1, 48, 96 and 192 kHz in every host. Add 88.2 and 176.4 kHz where the host supports them.

## Procedure

Allow about fifteen minutes per host. Use the release build of the version under test. Each test uses the same two files, generated with the CLI:

```sh
cirrus-cli generate sine qa-sine.wav --freq 1000 --level -20 --seconds 10 --rate <R>
cirrus-cli generate program qa-program.wav --rate <R>
```

### 1. Latency compensation (null test)

1. Create two tracks with `qa-sine.wav` on both.
2. Put Cirrus on track 1 with its defaults. The sine is far below the ceiling, so the limiter leaves it alone.
3. Invert the polarity of track 2 and play, or bounce the sum.
4. **Pass:** silence, below −100 dBFS RMS once the first 0.1 s is past. The real residual is about −126 dBFS. Being one sample off leaves about −38 dBFS, which is easy to hear.
5. Note the latency the host shows for Cirrus, if it shows one, and compare it with the table above.

### 2. Offline bounce matches realtime playback

1. Put `qa-program.wav` on a track with Cirrus on the master bus. Choose a destination and leave the output format at **Float 32-bit**: dither is random noise, so it can never null.
2. Bounce the master offline from the start of the session.
3. Record the master output in realtime from the same start, with the host's resample or record-master feature.
4. Line the two up at the session start, invert one and sum.
5. **Pass:** exact silence (−inf). Anything else is a host difference worth reporting. Note how big it is and where it starts.

Start both renders from the same position. The limiter's state depends on the audio before it, so renders from different start points differ until that history has passed. That is normal, not a parity failure.

### 3. Switching during playback

While `qa-program.wav` plays:

- toggle the limiter, the clipper and the host's bypass several times;
- move the lookahead;
- change the destination.

**Pass:** no dropouts, no repeated audio and no timing jumps; a module fades in or out over 10 ms. Then render with bypass automated on and off, and check the bounce against a playback recording, as in test 2.

### 4. Session reload

Save the session with non-default settings, close it and reopen it. **Pass:** the same settings, the same destination, and a bit-identical bounce.

## Recording results

Copy [qa/template.md](qa/template.md) to `qa/<version>.md` for each release and fill in one row per host, format and rate. Leave a test as **not tested** rather than blank, and say why. A release ships only when every row passes, or when each failure has an issue and a note explaining why it does not block.
