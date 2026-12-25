#!/bin/bash
# Makes all models that come with Spritz DJ from what their authors published.
#   tools/models/make.sh <folder for the models>
# Needs git, curl and a Python with requirements.txt. Each script checks what it starts from, and that its result
# hears the same as the original. The last bits can differ from one processor to another.
set -euo pipefail

if [ $# -ne 1 ]; then
    sed -n '2,5s/^# *//p' "$0" >&2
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
curl -fsSLO --retry 5 https://raw.githubusercontent.com/danigb/beat-this-rs/1ae768e78f1ad83b0ed3886241dc29ffde853c40/models/beat_this_small.onnx
python3 "$here/beat_this.py" beat_this beat_this_small.onnx "$to/beat_this_small1.onnx"

checkout https://github.com/a1ex90/MusicalKeyCNN MusicalKeyCNN 61d8fc170f262410f66a12057adffc5aceea0b2c
python3 "$here/key.py" MusicalKeyCNN "$to/keynet.onnx"

curl -fsSLO --retry 5 https://github.com/deezer/spleeter/releases/download/v1.4.0/4stems.tar.gz
python3 - <<'EOF'
import hashlib
with open("4stems.tar.gz", "rb") as file:
    if hashlib.file_digest(file, "sha256").hexdigest() != "3adb4a50ad4eb18c7c4d65fcf4cf2367a07d48408a5eb7d03cd20067429dfaa8":
        raise SystemExit("4stems.tar.gz isn't the file that Deezer published")
EOF
mkdir 4stems
tar xf 4stems.tar.gz -C 4stems
python3 "$here/spleeter.py" 4stems "$to"
curl -fsSLO --retry 5 https://raw.githubusercontent.com/deezer/spleeter/v1.4.0/LICENSE

{
    echo "The models in this folder were converted from the work of others, who published it under the MIT license."
    for license in "Beat This!:beat_this/LICENSE" "MusicalKeyCNN:MusicalKeyCNN/LICENSE" "Spleeter:LICENSE"; do
        printf '\n%s\n\n' "${license%%:*}"
        cat "${license#*:}"
    done
} > "$to/LICENSES.txt"

ls -l "$to"
