# Performance budgets

A mastering plugin sits at the end of the master bus, often next to a dozen others, and it runs at every sample rate a session can use. Issue #30 makes performance part of the M1 gate: Cirrus measures what it costs, writes the budgets down here, and CI fails a pull request that breaks them by a wide margin.

## Budgets

| What | Budget | Measured (reference machine) | Status |
|---|---|---|---|
| Delivery limiter, share of one core at 44.1 and 48 kHz | under 1.5% | 1.27% | met |
| Default chain (limiter, meters, translation), share of one core at 44.1 and 48 kHz | under 3% | 2.07% | met |
| Worst callback, 64 samples at 48 kHz, full chain | under 0.333 ms (a quarter of the 1.333 ms deadline) | 0.066 ms | met |
| Worst callback, 64 samples at 44.1 and 48 kHz, each linear-phase engine with its settings moving | under 0.333 ms | 0.021 ms (EQ), 0.040 ms (multiband) | met |
| Loading an instance (create, restore a session, prepare at 192 kHz, open the editor and draw its first frame) | under 200 ms | 50 ms, worst of 8 | met |

The reference machine is an Apple M2 (macOS 26.5, Apple clang 16, Release build). Shares are processing time over audio time on one core, in 512-sample blocks, best of three 20 s runs.

### Why 1.5% and 3%, not 1%

The issue's first figure was 1% for the limiter. The measured budgets replace it for three reasons.

First, the limiter does more than a plain peak limiter. It oversamples 4x, limits at the oversampled rate, and runs an 8x true-peak safety stage at the base rate so that the ceiling holds in dBTP (see [true-peak-limiting.md](true-peak-limiting.md)). At 48 kHz its cost splits like this:

| Part | Share of one core |
|---|---|
| Oversampling up and down (linear phase) | 0.41% |
| Main limiter at 4x | 0.25% |
| 8x safety detector and its limiter | 0.63% |

A sample-peak limiter at the base rate costs 0.08%. Most of the cost is the true-peak guarantee.

Second, the default chain also meters the input and output (BS.1770-5 loudness with 4x true peak, about 0.28% each) and runs the translation analysis (0.17%). These meters drive the Issues panel and loudness matching, so they belong in the budget a user experiences.

Third, the work fits easily in real time. The worst callback uses about a twentieth of its deadline, and at 2% of a core a single core runs about fifty instances.

Getting below 1% would mean single-precision filters or a cheaper true-peak design. Either changes the output, so the goldens would be regenerated and the true-peak gate (#28) run again. That trade is not worth making for M1.

### Higher sample rates

Costs grow with the rate, but more slowly than the rate itself, because oversampling drops to 2x at 96 kHz and to 1x at 192 kHz:

| | 44.1 kHz | 48 kHz | 96 kHz | 192 kHz |
|---|---|---|---|---|
| Delivery limiter | 1.25% | 1.27% | 2.00% | 2.93% |
| Default chain | 2.01% | 2.07% | 3.42% | 5.58% |
| Full chain | 2.62% | 2.74% | 4.31% | 6.07% |

The full chain switches every module on: the clipper (oversampled, drive 3 dB), the limiter, 24-bit dither with noise shaping, delta listening and platform-level monitoring. The budgets apply only at 44.1 and 48 kHz; the other rates are reported so that regressions show.

## How it is measured

`cirrus-cli bench` runs the gate. It plays 20 s of music-like stress: noise whose envelope swings up to 6 dB over full scale, so the limiter works most of the time, plus a 55 Hz bass. It measures:

- the share of one core taken by the delivery limiter alone, the default chain and the full chain, at 44.1, 48, 96 and 192 kHz;
- every callback of the full chain at 64 samples and 48 kHz, after a second of warm-up, reporting the mean, the 99.9th percentile and the worst.

The callback figures measure the code, not the operating system. The same audio plays five times through a fresh chain, so callback k does the same work in every pass, and its cost is its fastest pass. A callback that is slow because of what it computes is slow in all five, so it still counts. A callback that is slow because the thread was preempted or interrupted is slow in only one pass, so it drops out. On a shared CI runner a single interruption can take several milliseconds, which says nothing about Cirrus. The slowest single timing, interruptions included, is still printed for reference.

It also times every callback of each linear-phase engine at 64 samples, at 44.1 and 48 kHz, over 3 s after the warm-up and again fastest of five passes: the EQ with eight bands that use all four stereo entries, and the multiband compressor on four bands. Both design on the worker pool (`DesignMode::background`), and their settings move in every callback, so a design is always under way. A real block lasts 10.7 ms, enough for a worker to finish a design, but the bench runs far faster than real time, so after each callback it waits, untimed, for a design under way. Each design then lands at the next block and every block crossfades, which is the worst case.

`--check` returns exit code 1 if a budget is missed. `--margin X` multiplies the budgets, for machines slower or noisier than the reference.

The load time is the hidden Catch2 test `An instance loads in under 200 ms` (`tests/plugin/PerformanceTests.cpp`). It loads eight instances, the first one cold, and checks the slowest.

ctest runs both as `cli_bench` and `plugin_load_time`, labelled `perf`, one at a time. The sanitizer jobs skip the `perf` label, as timings in a sanitized Debug build mean nothing.

## In CI

Every build job runs `bench --check --margin 4` and adds the table to the job summary; `bench.json` is kept with the conformance results. GitHub's shared runners are slower and noisier than the reference machine, so the margin is there to catch large regressions, such as a filter that stops vectorizing or a stray allocation, without failing on noise. The figures on this page come from real hardware: run `cirrus-cli bench` on a Release build to reproduce them.

## Linear-phase engines

The linear-phase EQ and crossovers run FIRs of 2D + 1 taps (8193 at 48 kHz) as partitioned convolutions in blocks of P samples (512 at 48 kHz). Done the simple way, all of a block's work fell in the one callback that completed the block, and so did designing new filters when the settings changed. Issue #92 measured the EQ at about 0.2 ms for a block, and 4 to 4.5 ms for a block with a redesign, in a single callback: up to thirteen times the budget.

Two changes follow ADR 0003:

- **The convolution is spread over the next block.** When a block of input is complete, its work (an FFT per channel, the partition products and an inverse FFT per filter) is cut into steps with estimated costs, and each callback of the next block does the share due for the samples it brings. The output comes a block later, so the latency grows from D + P to D + 2P (5120 samples at 48 kHz, 107 ms). It stays constant, as ADR 0002 requires, and the output does not depend on the host's block size.
- **Filters are designed on a worker.** `WorkerPool` is one pool per process, shared by every instance: up to two low-priority threads, started when the first engine joins and stopped when the last leaves. The audio thread hands a design over through a single atomic state word, keeps running the old filters, and crossfades to the new ones at the first block after they are ready. It never locks and never wakes a thread, since waking one is a system call; the workers look for work every millisecond while an engine is in the pool. Offline renders and tests design in the callback instead (`DesignMode::synchronous`), so their output depends only on the input and the settings; once designs have landed, the two modes give the same output, bit for bit.

The worst callbacks are now 0.021 ms for the EQ and 0.040 ms for the multiband compressor, compressors included, with the settings moving in every callback.

## What was optimized

The first measurement put the default chain at 4.4% of a core. Profiling found three hot spots, and all three were rewritten without changing a single output sample:

- **The FIR filters** in oversampling, the true-peak detectors and the meter. Each now computes several outputs or phases at once, so the loops vectorize.
- **The translation analysis.** It ran two full true-peak meters only to read loudness. Its meters now skip the true peak (`LoudnessMeter::prepare (rate, channels, false)`).
- **Integrated loudness**, which was recomputed from the histogram on every read. It is now cached until the next 10 ms hop.

Every sum still runs in its original order, so the arithmetic is unchanged. Renders of every module match the previous version bit for bit at 44.1, 48 and 96 kHz and at several block sizes. Meter readings can differ in the last bit or two: the compiler may contract a multiply and an add into one fused operation in one loop shape but not the other, which moves a reading by about one part in 10^15.
