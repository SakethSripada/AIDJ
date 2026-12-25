#!/bin/bash
# Makes the finished application out of a build, signed for the Mac it runs on.
#   tools/mac/pack.sh <build folder> <where the application goes, ending in .app> [<folder of models>]
set -euo pipefail

if [ $# -lt 2 ] || [ $# -gt 3 ]; then
    sed -n '2,3s/^# *//p' "$0" >&2
    exit 2
fi

build=$1
app=$2
models=${3:-}

# Works on a copy, since a signature would be broken by the next build.
rm -rf "$app"
ditto "$build/src/app/SpritzDJ_artefacts/Release/Spritz DJ.app" "$app"

if [ -n "$models" ]; then
    mkdir -p "$app/Contents/Resources/Models"
    cp "$models"/* "$app/Contents/Resources/Models/"
fi

# From the inside out. Without an account at Apple this is all that can be signed, so a Mac that downloads the
# application asks before it opens it the first time.
find "$app/Contents/Frameworks" -name '*.dylib' -exec codesign --force --sign - {} + 2> /dev/null || true
codesign --force --sign - "$app/Contents/MacOS/spritz-dj-mcp"
codesign --force --sign - "$app"
codesign --verify --deep --strict "$app"
