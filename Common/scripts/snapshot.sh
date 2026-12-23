#!/bin/bash
# Pictures of a plugin's window with audio playing, no DAW needed. Runs "<Plugin>Tests snapshot <folder> args..." and prints where each picture is.
# Usage: snapshot.sh <plugin folder> <CMake target> [args...]. OUT=folder overrides <plugin>/Previews; OPEN=1 also opens them in Preview.
set -e -o pipefail   # pipefail: a crash after a picture is printed still counts
DIR="$(cd "$1" && pwd)"; NAME="$2"; shift 2; cd "$DIR"
[ -f build/build.ninja ] || cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build --target "${NAME}Tests" > build/build.log 2>&1 || { grep -E -A4 "error|FAILED" build/build.log; exit 1; }
OUT="${OUT:-$DIR/Previews}"; mkdir -p "$OUT"
"build/${NAME}Tests_artefacts/Release/${NAME}Tests" snapshot "$OUT" "$@" | while read -r f; do echo "$f"; [ -z "$OPEN" ] || open "$f"; done
