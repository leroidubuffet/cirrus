#!/usr/bin/env bash
# Packages a Windows release build (docs/releasing.md). Runs in Git Bash.
#
#   package-windows.sh <version> <build dir> <output dir>
#
# Writes to the output dir:
#   Cirrus-<version>-Windows-x64.exe      installer with one component per format
#   Cirrus-<version>-Windows-x64.zip      the same plugins, for manual installs
#   cirrus-cli-<version>-Windows-x64.zip  the offline renderer and delivery checks
#
# Signing is optional and driven by the environment (#5):
#   WINDOWS_CERTIFICATE           path to a .pfx code-signing certificate
#   WINDOWS_CERTIFICATE_PASSWORD  its password
# When set, the plugin binaries, the CLI and the installer are signed with a timestamp.
set -euo pipefail

version=${1:?usage: package-windows.sh <version> <build dir> <output dir>}
build=$(cd "${2:?build dir}" && pwd)
mkdir -p "${3:?output dir}"
out=$(cd "$3" && pwd)

artefacts="$build/plugin/Cirrus_artefacts/Release"
cli="$build/tools/cli/Release/cirrus-cli.exe"
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)

for f in "$artefacts/VST3/Cirrus.vst3" "$artefacts/CLAP/Cirrus.clap" "$artefacts/Standalone/Cirrus.exe" "$cli"; do
    if [ ! -e "$f" ]; then
        echo "package-windows.sh: missing $f; build the Release configuration first" >&2
        exit 1
    fi
done

iscc="${ISCC:-/c/Program Files (x86)/Inno Setup 6/ISCC.exe}"
if [ ! -x "$iscc" ]; then
    echo "package-windows.sh: Inno Setup 6 not found at $iscc (set ISCC)" >&2
    exit 1
fi

sign() {
    if [ -n "${WINDOWS_CERTIFICATE:-}" ]; then
        local signtool
        signtool=$(ls -d "/c/Program Files (x86)/Windows Kits/10/bin/"*/x64/signtool.exe | sort -V | tail -1)
        "$signtool" sign //f "$(cygpath -w "$WINDOWS_CERTIFICATE")" //p "$WINDOWS_CERTIFICATE_PASSWORD" \
            //fd sha256 //tr http://timestamp.digicert.com //td sha256 "$(cygpath -w "$1")"
        "$signtool" verify //pa "$(cygpath -w "$1")"
    fi
}

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

stage="$work/Cirrus-$version-Windows-x64"
mkdir -p "$stage"
cp -R "$artefacts/VST3/Cirrus.vst3" "$stage/"
cp "$artefacts/CLAP/Cirrus.clap" "$artefacts/Standalone/Cirrus.exe" "$stage/"
cp "$root/LICENSE" "$stage/LICENSE.txt"
sign "$stage/Cirrus.vst3/Contents/x86_64-win/Cirrus.vst3"
sign "$stage/Cirrus.clap"
sign "$stage/Cirrus.exe"

clidir="$work/cirrus-cli-$version"
mkdir -p "$clidir"
cp "$cli" "$clidir/"
cp "$root/LICENSE" "$clidir/LICENSE.txt"
sign "$clidir/cirrus-cli.exe"

"$iscc" //Q "//DVersion=$version" "//DSource=$(cygpath -w "$stage")" "//DOutput=$(cygpath -w "$out")" \
    "$(cygpath -w "$here/cirrus.iss")"
sign "$out/Cirrus-$version-Windows-x64.exe"

# Zip with CMake, which every runner has; Windows images do not all ship zip.
(cd "$work" && cmake -E tar cf "$out/Cirrus-$version-Windows-x64.zip" --format=zip "Cirrus-$version-Windows-x64")
(cd "$work" && cmake -E tar cf "$out/cirrus-cli-$version-Windows-x64.zip" --format=zip "cirrus-cli-$version")

ls -l "$out"
