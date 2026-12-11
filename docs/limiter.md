# Limiter

`core::Limiter` (issue #19) is a two-stage lookahead limiter. The Python reference is `reference/cirrus_ref/limiter.py`. The C++ class matches its golden outputs to within 1e-6 at 44.1, 48 and 96 kHz, including the zero-latency configuration.

## Settings

| Setting | Range | Default |
|---|---|---|
| Ceiling | −24 to 0 dBFS | −1 dBFS |
| Lookahead | 1 ms to the maximum prepared (5 ms) | 5 ms |
| Release (fast stage) | 1 to 2000 ms | 40 ms |
| Adaptive | 0 to 1 | 1 |

## How it works

The design follows Geraint Luff's Signalsmith article, "Designing a straightforward limiter" (2022), with a slow stage added for adaptive release. For each sample, with lookahead L:

1. **Required gain.** The gain that would put the loudest channel exactly at the ceiling, or 1 if it is already under. The channels are linked, so the stereo image never shifts.
2. **Hold.** A sliding minimum of the required gain over the last L + 1 samples, using a monotonic deque so each sample costs constant time.
3. **Slow stage.** It follows the held gain with a 400 ms attack and a 500 ms release, scaled by the Adaptive setting.
4. **Fast stage.** It takes whatever reduction the slow stage has not provided, applies it at once, and recovers with the Release time.
5. **Smoothing.** Two cascaded box filters, whose combined length matches the hold. The gain therefore ramps down smoothly over the lookahead and is fully down when the peak arrives.
6. **Guarantee.** The final gain is never above what the sample it is applied to requires.

**Why the ceiling holds.** Every value the box filters average is at or below the requirement of the sample being output, so their average is too. Step 6 only removes rounding. Tests check this on noise whose level jumps over a 60 dB range every 2 ms, at every lookahead and release setting, and while the lookahead changes between blocks.

## Adaptive release

A short overload is handled by the fast stage alone and recovers with the Release time. Sustained overload gradually moves into the slow stage, so recovery then follows the slow release. Isolated transients therefore recover quickly, and dense material does not pump.

Measured at 48 kHz with the default settings, recovery to within 0.1 dB of no reduction takes:

| Overload | Adaptive 1 | Adaptive 0 |
|---|---|---|
| A 1 ms burst, 7 dB over | 185 ms | 158 ms |
| 0.5 s of sustained overload, 7 dB over | 1.78 s | 158 ms |

## Latency

The audio is always delayed by the maximum lookahead given to `prepare` (240 samples at 48 kHz for 5 ms), whatever the Lookahead setting, and the gain is delayed to match. Changing the lookahead never changes the reported latency, as ADR 0002 requires. Prepared with a maximum of 0 ms, the limiter has no lookahead and no latency: it is the configuration for the Zero latency mode, at the cost of harder gain changes.

## Detection

By default the limiter controls sample peaks at the rate it runs at, and holds them exactly. That does not control the peaks between samples: on full-band noise driven into it, the output's sample peak is −1.00 dBFS but its true peak reaches +5 dBTP. Two interpolating detectors (`PeakDetection::truePeakInBlock` and `truePeak8x`) add the points between samples. The delivery limiter uses both to hold a dBTP ceiling; see [true-peak-limiting.md](true-peak-limiting.md).

## Other details

- A non-finite input sample (NaN or infinity) is output as 0 and forces full reduction around it, so it cannot pass through or upset the gain.
- `gainReductionDb()` reports the deepest reduction in the last block, for meters.
- Cost: 60 s of stereo 48 kHz audio renders in 0.06 s on an Apple M2, about 1000 times real time.

## Trying it

```
cirrus-cli render limit in.wav out.wav
```

This runs the default settings: −1 dBFS, 5 ms lookahead, 40 ms release, adaptive.
