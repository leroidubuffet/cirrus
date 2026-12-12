# 0002. Global phase modes and constant latency reporting

Date: 2026-12-05
Status: Proposed

## Context

Linear-phase EQ, linear-phase crossovers, STFT processing, limiter lookahead and oversampling filters each add latency; together they can reach hundreds of milliseconds. Many hosts only re-read reported latency when the transport stops, so latency that changes when modules are reordered or switched causes misalignment.

## Decision

1. One global phase setting applies to every module: **Zero latency**, **Natural** and **Linear**.
2. Each mode has a fixed, published latency budget per sample rate.
3. The plugin always reports the worst-case latency of the current mode. Configurations with less latency are padded with delay to match, so reordering or bypassing modules never changes reported latency.
4. Changing the global phase mode is the only action that changes reported latency, and the UI warns that some hosts apply it only after stopping playback.
5. ~~Zero latency is the default.~~ **Natural is the default** (amended 2026-12-12, below).

## Consequences

- Constant alignment in every host, at the cost of some unnecessary delay in light configurations.
- Latency budgets become test targets in CI and in the host QA matrix (issue #53).
- Users wanting minimum delay choose Zero latency mode explicitly.

## Alternatives considered

- Per-module phase settings: more control, but inconsistent behaviour and changing latency.
- Report actual latency dynamically: precise, but unreliable across hosts.

## Amendment, 2026-12-12: Natural is the default

The M1 chain is a delivery limiter (issue #24), and a true-peak limiter cannot have zero latency. Its oversampled block and lookahead fix it at 402 samples at 48 kHz, 379 at 44.1 kHz and 684 at 96 kHz. Holding a dBTP ceiling needs both. With the clipper's own oversampled block, the chain reports these latencies:

| Rate | Clipper | Limiter | Chain |
|---|---|---|---|
| 44.1 kHz | 90 | 379 | 469 samples (10.6 ms) |
| 48 kHz | 90 | 402 | 492 samples (10.3 ms) |
| 96 kHz | 83 | 684 | 767 samples (8.0 ms) |
| 192 kHz | 3 | 1186 | 1189 samples (6.2 ms) |

So:

- **Natural is the default mode**, and the only mode in M1. Its latency is the chain's: the clipper's oversampled block plus the true-peak limiter, reported once and constant whether either module is on (`core::Chain`).
- **Zero latency mode comes in M2.** With no oversampling and no lookahead it can only limit sample peaks, so the UI must say plainly that it does not guarantee a dBTP ceiling.
- **Points 1 to 4 stand.** A module that is off is replaced by a delay of the same length, and the host's bypass delays by the reported latency too, so the audio never moves in time.
