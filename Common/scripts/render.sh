#!/bin/bash
# Plays a sound file through a plugin with no DAW, writes the result to <plugin>/Renders, and reports loudness, peaks, stereo and tonal balance, with a picture.
# Usage: render.sh <plugin folder> <CMake target> [args...]   (run with no args for the full usage)
# OPEN=1 opens the pictures it writes.
set -e
DIR="$(cd "$1" && pwd)"; NAME="$2"; shift 2; HERE="$PWD"; cd "$DIR"
[ -f build/build.ninja ] || cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build --target "${NAME}Render" > build/build.log 2>&1 || { grep -E -A4 "error|FAILED" build/build.log; exit 1; }
cd "$HERE"; "$DIR/build/${NAME}Render_artefacts/Release/${NAME}Render" "$@" | while IFS= read -r l; do echo "$l"; if [ -n "$OPEN" ] && [[ "$l" == *.png ]]; then open "$l"; fi; done; exit ${PIPESTATUS[0]}
