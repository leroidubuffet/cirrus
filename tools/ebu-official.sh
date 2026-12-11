#!/bin/sh
# Runs the official EBU loudness test set through the meter and records the results.
#
#   tools/ebu-official.sh <folder with the unzipped EBU test set>
#
# Download the set yourself from https://tech.ebu.ch/publications/ebu_loudness_test_set
# and unzip it outside the repository, or into ebu-test-set/ (ignored by git).
# The EBU licenses these files for internal R&D only: never commit or upload them.
# Only the results table (file names and measured values) is written to the repo.
set -eu

if [ $# -ne 1 ] || [ ! -d "$1" ]; then
    echo "usage: $0 <folder with the unzipped EBU loudness test set>" >&2
    exit 2
fi

root=$(cd "$(dirname "$0")/.." && pwd)
cli=${CIRRUS_CLI:-$root/build/tools/cli/cirrus-cli}
out=$root/docs/conformance/ebu-official-results.md

if [ ! -x "$cli" ]; then
    echo "cirrus-cli not found at $cli; build first: cmake --build build" >&2
    exit 2
fi

table=$(mktemp)
trap 'rm -f "$table"' EXIT
status=0
"$cli" conformance --ebu-dir "$1" --markdown-out "$table" || status=$?

{
    echo "# EBU loudness test set: official files"
    echo
    echo "Measured locally with \`tools/ebu-official.sh\` on $(date -u +%Y-%m-%d) at commit"
    echo "\`$(git -C "$root" rev-parse --short HEAD)\` ($("$cli" --help | head -1 | cut -d: -f1))."
    echo "The test files are © EBU and are not part of this repository; see docs/conformance.md."
    echo
    cat "$table"
} > "$out"

echo "Results written to ${out#"$root"/}"
exit $status
