# Releasing

Beta and stable releases come out of the same pipeline (issue #26): `.github/workflows/release.yml` and the scripts in `tools/release/`. Pushing a tag builds the installers and the source archive and makes a **draft** GitHub release. Nothing is public until a maintainer has checked the draft and published it.

## What a release contains

| File | Contents |
|---|---|
| `Cirrus-<version>-macOS.pkg` | Installer, universal (Apple silicon and Intel), macOS 11 or later. One choice per format: VST3, AU, CLAP and the standalone app, installed to `/Library/Audio/Plug-Ins/…` and `/Applications` |
| `Cirrus-<version>-macOS.zip` | The same bundles, for manual installs |
| `Cirrus-<version>-Windows-x64.exe` | Installer: VST3 and CLAP in `Common Files`, and the standalone app |
| `Cirrus-<version>-Windows-x64.zip` | The same plugins, for manual installs |
| `cirrus-cli-<version>-<platform>.zip` | The offline renderer and delivery checks |
| `cirrus-<version>-source.tar.gz` | The complete source at the tag (AGPLv3). Dependencies are fetched at configure time, pinned in `cmake/Dependencies.cmake` |
| `SHA256SUMS` | Checksums of every file above |

There is no copy protection and no licence check. AAX is not built yet (ADR 0005).

## Cutting a release

1. Pick the version. Stable releases are `x.y.z`. Betas are `x.y.z-beta.N`, release candidates `x.y.z-rc.N`; anything after the hyphen marks the GitHub release as a pre-release.
2. On a branch, set `project(Cirrus VERSION x.y.z)` in `CMakeLists.txt`. The plugin reports this version to hosts, and the workflow refuses a tag that does not match it, so the installer and the plugin never disagree.
3. In `CHANGELOG.md`, rename `## [Unreleased]` to `## [<version>]` exactly as the tag will name it, without the `v` (for example `## [0.1.0-beta.1]`), and start a new empty `## [Unreleased]` above it. That section becomes the release notes; a tag without one fails.
4. Before the first public release, freeze the plugin IDs: remove the "provisional" line from [plugin-ids.md](plugin-ids.md).
5. Merge, and wait for CI on `main` to pass. The release workflow checks this: it runs the unit tests but not the validators or the sanitizers, so it only releases a commit that already passed all of them.
6. Tag the merge commit and push the tag:

   ```sh
   git checkout main && git pull
   git tag -a v0.1.0-beta.1 -m "Cirrus 0.1.0-beta.1"
   git push origin v0.1.0-beta.1
   ```

7. When the workflow finishes, open the draft under Releases. Download the installers, install them on a clean machine, and check that hosts find all formats. For a stable release, run the host QA in [host-qa.md](host-qa.md) on the release build first and commit its results in `docs/qa/<version>.md`.
8. Press Publish.

If something fails, delete the draft and the tag (`git push --delete origin v<version>`, then `git tag -d v<version>`), fix it on `main`, and tag again.

## Dry runs

A pull request that changes `release.yml`, `tools/release/` or `CHANGELOG.md` runs the same jobs as a dry run. The version is `<cmake version>-dev.<commit>`, the notes come from `## [Unreleased]`, and the files are kept as workflow artifacts for 14 days. Nothing is published. The workflow can also be started by hand from the Actions tab.

To package locally on a Mac, from a universal Release build:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"
cmake --build build
tools/release/package-macos.sh 0.1.0-dev.local build dist
```

## Signing

Builds are **unsigned** until the certificates from #5 exist. The release notes then say so and explain how to open an unsigned installer: right-click and Open on macOS, More info and Run anyway in Windows SmartScreen.

Signing turns on by itself when these repository secrets are set (Settings, Secrets and variables, Actions). No change to the workflow is needed.

| Secret | Contents |
|---|---|
| `MACOS_CERTIFICATE_P12` | Base64 of a `.p12` export holding both the Developer ID Application and Developer ID Installer certificates with their private keys |
| `MACOS_CERTIFICATE_PASSWORD` | The `.p12` password |
| `MACOS_SIGN_IDENTITY` | `Developer ID Application: <name> (<team ID>)` |
| `MACOS_INSTALLER_IDENTITY` | `Developer ID Installer: <name> (<team ID>)` |
| `MACOS_NOTARY_KEY_P8` | Base64 of an App Store Connect API key (`.p8`) with the Developer role |
| `MACOS_NOTARY_KEY_ID` | That key's ID |
| `MACOS_NOTARY_ISSUER_ID` | The issuer ID shown above the keys in App Store Connect |
| `WINDOWS_CERTIFICATE_PFX` | Base64 of a code-signing `.pfx` |
| `WINDOWS_CERTIFICATE_PASSWORD` | The `.pfx` password |

Make the base64 values with `base64 -i file | pbcopy` on macOS.

On macOS every bundle and the CLI are signed with the hardened runtime and a secure timestamp, the installer is signed, notarized and stapled. On Windows the plugin binaries, the CLI and the installer are signed with a SHA-256 timestamp. The certificates live only in a temporary keychain or file for the length of the job, which deletes them at the end even when a step fails.

Code-signing certificates issued for Windows since June 2023 keep their private key in hardware, so a `.pfx` may not be available from the issuer chosen in #5. If it is not, the Windows signing step changes to the provider's signing tool or cloud service; the rest of the pipeline stays as it is.

## Still to come in #26

- Opt-in crash reporting that never sends audio.
- A beta channel and feature flags.
