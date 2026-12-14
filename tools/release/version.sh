#!/usr/bin/env bash
# Works out what a release build is called (docs/releasing.md).
#
#   version.sh <git ref>
#
# A tag v1.2.3 or v1.2.3-beta.1 must match the version in CMakeLists.txt (1.2.3), so the
# plugin never reports a version other than the one its installer names. Any other ref is a
# dry run, named <cmake version>-dev.<short sha>, and is never published.
#
# Prints key=value lines for $GITHUB_OUTPUT: version, prerelease (true or false), publish.
set -euo pipefail

ref=${1:?usage: version.sh <git ref>}
root=$(cd "$(dirname "$0")/../.." && pwd)

cmake_version=$(sed -nE 's/^project\(Cirrus VERSION ([0-9]+\.[0-9]+\.[0-9]+).*/\1/p' "$root/CMakeLists.txt")
if [ -z "$cmake_version" ]; then
    echo "version.sh: no project(Cirrus VERSION x.y.z) in CMakeLists.txt" >&2
    exit 1
fi

tag=${ref#refs/tags/}
if [ "$tag" != "$ref" ] || [[ "$ref" == v[0-9]* ]]; then
    if ! [[ "$tag" =~ ^v([0-9]+\.[0-9]+\.[0-9]+)(-[0-9A-Za-z.]+)?$ ]]; then
        echo "version.sh: tag $tag is not v<major>.<minor>.<patch>[-<prerelease>]" >&2
        exit 1
    fi
    if [ "${BASH_REMATCH[1]}" != "$cmake_version" ]; then
        echo "version.sh: tag $tag does not match CMakeLists.txt ($cmake_version); bump the project version first" >&2
        exit 1
    fi
    version=${tag#v}
    prerelease=false
    if [ -n "${BASH_REMATCH[2]}" ]; then prerelease=true; fi
    publish=true
else
    sha=$(git -C "$root" rev-parse --short=8 HEAD)
    version="$cmake_version-dev.$sha"
    prerelease=true
    publish=false
fi

echo "version=$version"
echo "prerelease=$prerelease"
echo "publish=$publish"
