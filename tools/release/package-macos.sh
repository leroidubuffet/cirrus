#!/usr/bin/env bash
# Packages a macOS release build (docs/releasing.md).
#
#   package-macos.sh <version> <build dir> <output dir>
#
# Writes to the output dir:
#   Cirrus-<version>-macOS.pkg      installer with one choice per format
#   Cirrus-<version>-macOS.zip      the same bundles, for manual installs
#   cirrus-cli-<version>-macOS.zip  the offline renderer and delivery checks
#
# Signing is optional and driven by the environment, so the same script makes unsigned
# builds today and signed ones once the certificates exist (#5):
#   MACOS_SIGN_IDENTITY       "Developer ID Application: ..."  signs bundles and the CLI
#   MACOS_INSTALLER_IDENTITY  "Developer ID Installer: ..."    signs the .pkg
#   MACOS_KEYCHAIN            keychain holding both identities (optional)
#   MACOS_NOTARY_KEY, MACOS_NOTARY_KEY_ID, MACOS_NOTARY_ISSUER
#                             App Store Connect API key (.p8 path, key ID, issuer ID):
#                             notarizes and staples the .pkg
set -euo pipefail

version=${1:?usage: package-macos.sh <version> <build dir> <output dir>}
build=$(cd "${2:?build dir}" && pwd)
mkdir -p "${3:?output dir}"
out=$(cd "$3" && pwd)

artefacts="$build/plugin/Cirrus_artefacts/Release"
cli="$build/tools/cli/cirrus-cli"
root=$(cd "$(dirname "$0")/../.." && pwd)
id=io.github.leroidubuffet.cirrus  # docs/plugin-ids.md

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# Each format and its install location. The system folders, not the user's, so every user
# on the machine sees the plugin, as hosts and auval expect.
formats=(vst3 au clap app)
bundle_vst3="VST3/Cirrus.vst3";     dest_vst3="/Library/Audio/Plug-Ins/VST3"
bundle_au="AU/Cirrus.component";    dest_au="/Library/Audio/Plug-Ins/Components"
bundle_clap="CLAP/Cirrus.clap";     dest_clap="/Library/Audio/Plug-Ins/CLAP"
bundle_app="Standalone/Cirrus.app"; dest_app="/Applications"
title_vst3="VST3";  title_au="Audio Unit";  title_clap="CLAP";  title_app="Standalone application"

for f in "${formats[@]}"; do
    b="bundle_$f"
    if [ ! -d "$artefacts/${!b}" ]; then
        echo "package-macos.sh: missing $artefacts/${!b}; build the Release configuration first" >&2
        exit 1
    fi
done
if [ ! -x "$cli" ]; then
    echo "package-macos.sh: missing $cli" >&2
    exit 1
fi

# Releases are universal: one download for Apple silicon and Intel.
for binary in "$artefacts/VST3/Cirrus.vst3/Contents/MacOS/Cirrus" "$cli"; do
    archs=$(lipo -archs "$binary")
    if [[ " $archs " != *" arm64 "* || " $archs " != *" x86_64 "* ]]; then
        echo "package-macos.sh: $binary is $archs, not universal; configure with CMAKE_OSX_ARCHITECTURES=\"arm64;x86_64\"" >&2
        exit 1
    fi
done

keychain_args=()
if [ -n "${MACOS_KEYCHAIN:-}" ]; then keychain_args=(--keychain "$MACOS_KEYCHAIN"); fi

sign() {
    if [ -n "${MACOS_SIGN_IDENTITY:-}" ]; then
        # Hardened runtime and a secure timestamp: both required for notarization.
        codesign --force --options runtime --timestamp ${keychain_args[@]+"${keychain_args[@]}"} \
            --sign "$MACOS_SIGN_IDENTITY" "$1"
        codesign --verify --strict --verbose=2 "$1"
    fi
}

# Stage a copy of every bundle, signed when an identity is set.
for f in "${formats[@]}"; do
    b="bundle_$f"
    mkdir -p "$work/stage/$f"
    ditto "$artefacts/${!b}" "$work/stage/$f/$(basename "${!b}")"
    sign "$work/stage/$f/$(basename "${!b}")"
done
mkdir -p "$work/cli/cirrus-cli-$version"
ditto "$cli" "$work/cli/cirrus-cli-$version/cirrus-cli"
sign "$work/cli/cirrus-cli-$version/cirrus-cli"
cp "$root/LICENSE" "$work/cli/cirrus-cli-$version/LICENSE"

# One component package per format, so the installer can offer each as a choice.
mkdir -p "$work/scripts/au" "$work/pkgs"
cat > "$work/scripts/au/postinstall" <<'POSTINSTALL'
#!/bin/sh
# Make macOS rescan Audio Units, so hosts see Cirrus without a restart.
killall -9 AudioComponentRegistrar 2>/dev/null || true
exit 0
POSTINSTALL
chmod +x "$work/scripts/au/postinstall"

for f in "${formats[@]}"; do
    d="dest_$f"
    # By default pkgbuild "relocates" a bundle to wherever a copy with the same ID was found,
    # which can install over a stray build in a user's Downloads. Install where we say.
    pkgbuild --analyze --root "$work/stage/$f" "$work/$f.plist" > /dev/null
    plutil -replace 0.BundleIsRelocatable -bool NO "$work/$f.plist"
    scripts=()
    if [ "$f" = au ]; then scripts=(--scripts "$work/scripts/au"); fi
    pkgbuild --root "$work/stage/$f" --component-plist "$work/$f.plist" \
        --identifier "$id.$f" --version "$version" --install-location "${!d}" \
        ${scripts[@]+"${scripts[@]}"} "$work/pkgs/$id.$f.pkg" > /dev/null
done

{
    cat <<HEAD
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>Cirrus $version</title>
    <options customize="allow" require-scripts="false" hostArchitectures="arm64,x86_64"/>
    <domains enable_localSystem="true"/>
    <os-version min="11.0"/>
    <license file="LICENSE.txt"/>
    <choices-outline>
HEAD
    for f in "${formats[@]}"; do echo "        <line choice=\"$f\"/>"; done
    echo "    </choices-outline>"
    for f in "${formats[@]}"; do
        t="title_$f"; d="dest_$f"
        cat <<CHOICE
    <choice id="$f" title="${!t}" description="Installs to ${!d}">
        <pkg-ref id="$id.$f"/>
    </choice>
    <pkg-ref id="$id.$f" version="$version">$id.$f.pkg</pkg-ref>
CHOICE
    done
    echo "</installer-gui-script>"
} > "$work/distribution.xml"

mkdir -p "$work/resources"
cp "$root/LICENSE" "$work/resources/LICENSE.txt"

pkg="$out/Cirrus-$version-macOS.pkg"
productbuild --distribution "$work/distribution.xml" --package-path "$work/pkgs" \
    --resources "$work/resources" "$work/unsigned.pkg" > /dev/null
if [ -n "${MACOS_INSTALLER_IDENTITY:-}" ]; then
    productsign --timestamp ${keychain_args[@]+"${keychain_args[@]}"} --sign "$MACOS_INSTALLER_IDENTITY" "$work/unsigned.pkg" "$pkg"
    pkgutil --check-signature "$pkg"
else
    mv "$work/unsigned.pkg" "$pkg"
fi

if [ -n "${MACOS_NOTARY_KEY:-}" ]; then
    if [ -z "${MACOS_INSTALLER_IDENTITY:-}" ]; then
        echo "package-macos.sh: notarization needs a signed installer (MACOS_INSTALLER_IDENTITY)" >&2
        exit 1
    fi
    xcrun notarytool submit "$pkg" --key "$MACOS_NOTARY_KEY" --key-id "$MACOS_NOTARY_KEY_ID" \
        --issuer "$MACOS_NOTARY_ISSUER" --wait --timeout 1h
    xcrun stapler staple "$pkg"
    xcrun stapler validate "$pkg"
fi

# Zips keep bundle metadata and signatures with ditto, not zip.
mkdir -p "$work/zip/Cirrus-$version-macOS"
for f in "${formats[@]}"; do
    ditto "$work/stage/$f" "$work/zip/Cirrus-$version-macOS"
done
cp "$root/LICENSE" "$work/zip/Cirrus-$version-macOS/LICENSE"
ditto -c -k --norsrc --noextattr --keepParent "$work/zip/Cirrus-$version-macOS" "$out/Cirrus-$version-macOS.zip"
ditto -c -k --norsrc --noextattr --keepParent "$work/cli/cirrus-cli-$version" "$out/cirrus-cli-$version-macOS.zip"

ls -l "$out"
