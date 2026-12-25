#!/bin/bash
# Builds the application on this Mac and puts it into the Applications folder.
#
#   tools/mac/build.sh [--models <folder>] [--to <folder>]
#
#   --models <folder>  puts the models in this folder (*.onnx) into the application; otherwise they are
#                      downloaded from its settings when they are wanted
#   --to <folder>      puts the application there instead of into Applications
set -euo pipefail

stop()
{
    printf '%s\n' "$@" >&2
    exit 1
}

models=
folder=/Applications

while [ $# -gt 0 ]; do
    case $1 in
        --models)
            ls "${2:-}"/*.onnx > /dev/null 2>&1 || stop "There are no models in '${2:-}'."
            models=$(cd "$2" && pwd)
            shift 2 ;;
        --to)
            [ -d "${2:-}" ] || stop "There is no folder '${2:-}'."
            folder=$(cd "$2" && pwd)
            shift 2 ;;
        *)
            sed -n '2,8s/^# \{0,1\}//p' "$0" >&2
            exit 2 ;;
    esac
done

[ "$(uname)" = Darwin ] || stop "This script is for macOS; README.md says how to build elsewhere."
[ -w "$folder" ] || stop "You can't write to $folder. Choose another place, for example: --to ~/Applications"

# Everything that is missing is named at once.
missing=()
xcrun --find clang++ > /dev/null 2>&1 || missing+=("Apple's compiler: xcode-select --install")
command -v ninja > /dev/null || missing+=("Ninja: brew install ninja")

if ! command -v cmake > /dev/null; then
    missing+=("CMake: brew install cmake")
else
    version=$(cmake --version | sed -n '1s/[^0-9]*\([0-9]*\)\.\([0-9]*\).*/\1 \2/p')
    [ "${version% *}" -gt 3 ] || [ "${version#* }" -ge 28 ] || missing+=("CMake 3.28 or newer: brew upgrade cmake")
fi

[ ${#missing[@]} -eq 0 ] || stop "Install these first, then run this again:" "${missing[@]/#/  }"

cd "$(dirname "$0")/../.."
build=build-mac
name="Spritz DJ.app"

cmake -S . -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSPRITZ_BUILD_TESTS=OFF
cmake --build $build --target SpritzDJ
tools/mac/pack.sh $build "$build/$name" ${models:+"$models"}

! pgrep -x "Spritz DJ" > /dev/null || stop "It is built. Quit the running Spritz DJ, then run this again to replace it."

rm -rf "${folder:?}/$name"
ditto "$build/$name" "$folder/$name"
echo "Done: $folder/$name"
