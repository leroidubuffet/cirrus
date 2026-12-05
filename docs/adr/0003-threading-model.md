# 0003. Threading model

Date: 2026-12-05
Status: Proposed

## Context

The audio callback must be real-time safe. Several features need heavy, non-real-time work: FIR design, codec round trips (AAC, Opus, Vorbis), whole-file analysis, display FFTs and later ML inference. Album sessions may run many instances in one process, and some hosts render offline faster than real time.

## Decision

1. **Audio thread:** no allocation, locks, system calls or logging. Enforced in CI with LLVM RealtimeSanitizer (`-fsanitize=realtime`).
2. **Worker pool:** one shared, capped pool per process (a singleton across instances), running at low priority. It handles FIR design, codec checks, analysis and display FFTs.
3. **Hand-off:** lock-free single-producer single-consumer FIFOs between the audio thread and workers, and between the audio thread and the UI.
4. **Real-time helpers:** any helper thread that must meet audio deadlines joins the host's macOS audio workgroup.
5. **Offline rendering:** background analysis pauses while the host renders offline; the codec check runs once after the render.
6. **ML inference:** runs in a separate helper process (from M3), so crashes or memory spikes cannot take down the host.
7. **Bursty FFT work:** STFT and partitioned convolution spread work across callbacks, or move to a worker with a fixed added latency; worst-case callback time is a CI metric.

## Consequences

- Predictable audio-thread cost; background results arrive with a visible delay.
- Instances share resources fairly in large sessions.
- Inter-process communication is needed for ML, adding complexity in M3.

## Alternatives considered

- One worker thread per instance: simpler, but oversubscribes CPU in album sessions.
- In-process ML: simpler, but a crash or out-of-memory error would kill the host.
