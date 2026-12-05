# 0004. State, algorithm versioning and plugin identity

Date: 2026-12-05
Status: Proposed

## Context

User research ranks broken recall after updates as a recurring pain: plugin ID changes and DSP updates that change the sound lead professionals to print processed tracks before updating. Cirrus promises exact recall.

## Decision

1. **Plugin identity never changes.** Manufacturer code, plugin codes, VST3 class IDs, AAX IDs and CLAP IDs are fixed at first release and recorded in this repository.
2. **Per-module algorithm versions.** Every module stores the version of the algorithm it used. Improved algorithms ship alongside old ones; existing sessions keep their stored version until the user chooses to upgrade a module.
3. **Versioned state.** Saved state carries a schema version and migrates forward only through tested migration functions. Unknown future versions load read-only with a warning.
4. **Recall test in CI.** A library of saved states from every release must recall bit for bit, rendered through the offline CLI.
5. **Readable export.** Settings can be exported as human-readable text (JSON) for archives and client notes.

## Consequences

- Old algorithms must be kept and tested indefinitely, increasing code size.
- Bit-for-bit recall requires deterministic builds: no fast-math on audio paths and a deterministic FFT build.
- Users get explicit control over when a session's sound changes.

## Alternatives considered

- Always use the latest algorithm: simpler, but breaks the recall promise.
