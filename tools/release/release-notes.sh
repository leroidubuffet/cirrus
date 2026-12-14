#!/usr/bin/env bash
# Writes the GitHub release notes for a version (docs/releasing.md).
#
#   release-notes.sh <version> [signed|unsigned]
#
# The body is the "## [<version>]" section of CHANGELOG.md; a dry run (a -dev. version) uses
# "## [Unreleased]". A tagged version with no section is an error: every release says what
# changed. A footer follows with the licence, the source archive and how to verify downloads.
set -euo pipefail

version=${1:?usage: release-notes.sh <version> [signed|unsigned]}
signing=${2:-unsigned}
root=$(cd "$(dirname "$0")/../.." && pwd)

heading=$version
case "$version" in *-dev.*) heading=Unreleased ;; esac

body=$(awk -v h="## [$heading]" '
    index($0, h) == 1 { found = 1; next }
    found && /^## \[/ { exit }
    found { print }
' "$root/CHANGELOG.md" | sed -e '/./,$!d')  # drop leading blank lines

if [ -z "$(printf '%s' "$body" | tr -d '[:space:]')" ]; then
    echo "release-notes.sh: CHANGELOG.md has no \"## [$heading]\" section, or it is empty" >&2
    exit 1
fi

printf '%s\n' "$body"
cat <<FOOTER

---

Cirrus is free software under the GNU Affero General Public License v3.0, with no copy protection. The complete source for this release is \`cirrus-$version-source.tar.gz\`; dependencies are fetched at configure time, pinned in \`cmake/Dependencies.cmake\`.

Check a download with \`shasum -a 256 -c SHA256SUMS\` (macOS) or \`sha256sum -c SHA256SUMS\` (Linux, Git Bash).
FOOTER

if [ "$signing" = unsigned ]; then
    cat <<'UNSIGNED'

**These builds are not signed.** macOS asks for confirmation the first time: right-click the installer, choose Open, then Open again. Windows SmartScreen shows "Windows protected your PC": choose More info, then Run anyway.
UNSIGNED
fi
