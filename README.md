# Cirrus

A "glass box" mastering processor (VST3, AU, AAX, CLAP) built around verifiable delivery quality: true-peak accuracy, codec-aware delivery checks, measured aliasing and an assistant that only moves visible controls.

## Status

Phase 0 (foundations). Progress is tracked in GitHub Issues, grouped by milestone:

| Milestone | Scope |
| --- | --- |
| Phase 0 | User research, legal review, signing accounts, reference machines, first decision records |
| M0 | Repository, CI, offline renderer, golden files, BS.1770-5 meter |
| M1 | Delivery limiter MVP: clipper, limiter with 8x true-peak detection, codec round trip, delivery report |
| M2 | Full chain: EQ, resonance control, dynamics, colour, imaging |
| M3 | Assistant: ARA2 analysis, reference matching, parameter estimation |

A milestone closes only when all of its issues labelled `gate` are closed.

## Documents

- Design and implementation challenges: https://claude.ai/artifact/JyWu5C1jHJan8TkV5Kta5X
- Development plan: https://claude.ai/artifact/EzYPq6eCVkpohMWGJTSGjB
- Research (December 2026): [`docs/research`](docs/research)

## Building

Requirements: CMake 3.22 or later, Ninja (optional), and Xcode on macOS or Visual Studio 2022 on Windows. JUCE 9, clap-juce-extensions and Catch2 are downloaded at configure time, pinned in `cmake/Dependencies.cmake`.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"
cmake --build build
ctest --test-dir build --output-on-failure
```

Plugins are written to `build/plugin/Cirrus_artefacts/Release/` in VST3, AU, CLAP and Standalone formats. AAX is built only when `-DCIRRUS_AAX_SDK_PATH=/path/to/aax-sdk` is given (see issues #4 and #58). To build only the DSP core and its tests, pass `-DCIRRUS_BUILD_PLUGIN=OFF`.

Plugin IDs are recorded in [`docs/plugin-ids.md`](docs/plugin-ids.md).

## License

Cirrus is free software under the [GNU Affero General Public License v3.0](LICENSE). JUCE is used under its AGPLv3 option. Third-party dependencies must use licences compatible with AGPLv3.

## Planned layout

| Folder | Contents |
| --- | --- |
| `core/` | Pure C++ DSP library, unit tested |
| `plugin/` | JUCE shell: formats, parameters, state, UI |
| `reference/` | Python prototypes and golden outputs |
| `tools/` | Offline CLI renderer, benchmark harness, ABX listening app |
| `tests/` | Unit, golden-file, compliance, aliasing and host tests |
| `docs/` | Algorithm specs, decision records, measurement methods, research |
