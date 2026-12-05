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
5. Zero latency is the default.

## Consequences

- Constant alignment in every host, at the cost of some unnecessary delay in light configurations.
- Latency budgets become test targets in CI and in the host QA matrix (issue #53).
- Users wanting minimum delay choose Zero latency mode explicitly.

## Alternatives considered

- Per-module phase settings: more control, but inconsistent behaviour and changing latency.
- Report actual latency dynamically: precise, but unreliable across hosts.
