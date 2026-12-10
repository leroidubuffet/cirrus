# 0005. Framework and plugin formats

Date: 2026-12-05
Status: Proposed

## Context

Cirrus must run in the main mastering hosts: Logic, Pro Tools, REAPER, Live, Cubase and FL Studio. CLAP is growing but, as of 2026, is still missing from Logic and Pro Tools. The DSP must be testable without a plugin host.

## Decision

1. **Framework:** JUCE 9 for the plugin shell, UI and formats, used under its AGPLv3 option to match the project licence.
2. **Formats:** VST3 and AU from JUCE; CLAP through clap-juce-extensions as an additional format. AAX is deferred (see Amendments).
3. **DSP core:** a separate C++ library in `core/` with no JUCE dependency, used by the plugin, the offline CLI renderer and the test harness.
4. **Platforms:** macOS (Apple Silicon and Intel) and Windows x64 from M0. Windows ARM64 is reconsidered after M1.
5. **Build:** CMake, with dependencies pinned by version.
6. **UI rendering:** GPU-backed rendering (Metal on macOS, Direct2D on Windows through JUCE) with accessibility exposed through JUCE's accessibility layer.

## Consequences

- Cirrus is licensed under AGPLv3, so every dependency must be AGPLv3-compatible.
- Pro Tools users cannot use Cirrus until AAX is added.
- Keeping `core/` free of JUCE requires its own small utilities (FIFOs, smoothing, SIMD wrappers).

## Amendments

- 2026-12-08: JUCE 8 replaced by JUCE 9 (9.0.7). JUCE 9 was released in July 2026, keeps the AGPLv3 option, and JUCE 8 now receives only security releases. clap-juce-extensions tests against JUCE 9.
- 2026-12-10: AAX deferred until after 1.0, and added only if Pro Tools users ask for it.
  - Licence: not a blocker. The AAX SDK bundled with JUCE 9 (`LICENSE.txt`, Avid 2024) may be used under GPLv3, and AGPLv3 section 13 permits combining with GPLv3 code. Findings are recorded in issue #58.
  - Signing is the cost: shipping Pro Tools only loads plugins signed with PACE tools. Getting them needs Avid approval (reported to take weeks or months) and a physical iLok, and the free tools sign locally only, so every release would be signed by hand.
  - The mastering hosts Cirrus targets (WaveLab, Sequoia, Pyramix, Logic, REAPER, Live, Cubase, Studio One) all load VST3 or AU.
  - Adding AAX later: append AAX to the plugin formats, set an AAX category, then complete issue #4.

## Alternatives considered

- iPlug2 or a custom framework: lighter, but less mature accessibility and AAX support.
- CLAP as the primary format: not yet supported in Logic or Pro Tools.
