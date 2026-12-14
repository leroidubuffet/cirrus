#!/usr/bin/env bash
# Checks that a release build calls itself what the release is called (docs/releasing.md).
#
#   check-label.sh <cirrus-cli> <version>
#
# The label decides the channel, and the channel decides which feature flags a build offers,
# so a stable tag must never ship a binary built as dev or beta. Prints the build's flags.
set -euo pipefail

cli=${1:?usage: check-label.sh <cirrus-cli> <version>}
version=${2:?usage: check-label.sh <cirrus-cli> <version>}

json=$("$cli" version --json | tr -d '\r')
label=$(printf '%s\n' "$json" | sed -nE 's/^  "label": "(.*)",$/\1/p')
channel=$(printf '%s\n' "$json" | sed -nE 's/^  "channel": "(.*)",$/\1/p')

case "$version" in
    *-dev*) expected=dev ;;
    *-*) expected=beta ;;
    *) expected=stable ;;
esac

"$cli" version
if [ "$label" != "$version" ] || [ "$channel" != "$expected" ]; then
    echo "check-label.sh: the build is $label ($channel); the release is $version ($expected)" >&2
    exit 1
fi
