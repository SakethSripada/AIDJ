#!/bin/bash
# Makes all models that come with AIDJ from what their authors published.
#   tools/models/make.sh <folder for the models>
# Needs git, curl and a Python with requirements.txt. Works in a temporary folder.
set -euo pipefail

if [ $# -ne 1 ]; then
    sed -n '2,4s/^# *//p' "$0" >&2
    exit 2
fi

here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1"
to=$(cd "$1" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"

checkout() {
    git init -q "$2"
    git -C "$2" fetch -q --depth 1 "$1" "$3"
    git -C "$2" checkout -q FETCH_HEAD
}

checkout https://github.com/CPJKU/beat_this beat_this b95c8ab0c58c2d9fcfd40508ae8dffbc05ac4f5c
curl -fsSLO https://raw.githubusercontent.com/danigb/beat-this-rs/1ae768e78f1ad83b0ed3886241dc29ffde853c40/models/beat_this_small.onnx
python3 "$here/beat_this.py" beat_this beat_this_small.onnx "$to/beat_this_small1.onnx"

checkout https://github.com/a1ex90/MusicalKeyCNN MusicalKeyCNN 61d8fc170f262410f66a12057adffc5aceea0b2c
python3 "$here/key.py" MusicalKeyCNN "$to/keynet.onnx"

curl -fsSLO https://github.com/deezer/spleeter/releases/download/v1.4.0/4stems.tar.gz
mkdir 4stems
tar xf 4stems.tar.gz -C 4stems
python3 "$here/spleeter.py" 4stems "$to"
curl -fsSLO https://raw.githubusercontent.com/deezer/spleeter/v1.4.0/LICENSE

{
    echo "The models in this folder were converted from the work of others, who published it under the MIT license."
    for license in "Beat This!:beat_this/LICENSE" "MusicalKeyCNN:MusicalKeyCNN/LICENSE" "Spleeter:LICENSE"; do
        printf '\n%s\n\n' "${license%%:*}"
        cat "${license#*:}"
    done
} > "$to/LICENSES.txt"

# The program trusts only the files that it knows, so others would be of no use.
for model in "$to"/*.onnx; do
    sum=$(python3 -c 'import hashlib, sys; print(hashlib.sha256(open(sys.argv[1], "rb").read()).hexdigest())' "$model")
    grep -q "$(basename "$model").*$sum" "$here/../../src/analysis/models/ModelFiles.cpp" || { echo "$model came out differently: $sum" >&2; exit 1; }
done
ls -l "$to"
