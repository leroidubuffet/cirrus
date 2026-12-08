# 0005. Framework and plugin formats

Date: 2026-12-05
Status: Proposed

## Context

Cirrus must run in the main mastering hosts: Logic, Pro Tools, REAPER, Live, Cubase and FL Studio. CLAP is growing but, as of 2026, is still missing from Logic and Pro Tools. The DSP must be testable without a plugin host.

## Decision

1. **Framework:** JUCE 9 for the plugin shell, UI and formats, used under its AGPLv3 option to match the project licence.
2. **Formats:** VST3, AU and AAX from JUCE; CLAP through clap-juce-extensions as an additional format.
3. **DSP core:** a separate C++ library in `core/` with no JUCE dependency, used by the plugin, the offline CLI renderer and the test harness.
4. **Platforms:** macOS (Apple Silicon and Intel) and Windows x64 from M0. Windows ARM64 is reconsidered after M1.
5. **Build:** CMake, with dependencies pinned by version.
6. **UI rendering:** GPU-backed rendering (Metal on macOS, Direct2D on Windows through JUCE) with accessibility exposed through JUCE's accessibility layer.

## Consequences

- Cirrus is licensed under AGPLv3, so every dependency must be AGPLv3-compatible.
- AAX needs the Avid agreement and PACE signing (issue #4), and the AAX SDK's terms must allow use in an open-source project (issue #58).
- Keeping `core/` free of JUCE requires its own small utilities (FIFOs, smoothing, SIMD wrappers).

## Amendments

- 2026-12-08: JUCE 8 replaced by JUCE 9 (9.0.7). JUCE 9 was released in July 2026, keeps the AGPLv3 option, and JUCE 8 now receives only security releases. clap-juce-extensions tests against JUCE 9.

## Alternatives considered

- iPlug2 or a custom framework: lighter, but less mature accessibility and AAX support.
- CLAP as the primary format: not yet supported in Logic or Pro Tools.
