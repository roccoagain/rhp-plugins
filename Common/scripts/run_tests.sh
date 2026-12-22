#!/bin/bash
# Builds a plugin's tests, then runs sections side by side (up to 6 at once); solo sections (CPU timing, the window) run alone afterwards so they aren't skewed.
# Usage: run_tests.sh <plugin folder> <CMake target> "<side-by-side sections>" "<solo sections>" [section [args...]]
# Given a section after the lists, only that one runs, in the foreground, with its arguments. A section "sound:2/5" runs as "sound 2/5".
DIR="$(cd "$1" && pwd)"; NAME="$2"; S="$3"; SOLO="$4"; shift 4; cd "$DIR"
[ -f build/build.ninja ] || cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build --target "${NAME}Tests" > build/build.log 2>&1 || { grep -E -A4 "error|FAILED" build/build.log; exit 1; }
T="$DIR/build/${NAME}Tests_artefacts/Release/${NAME}Tests"; [ -n "$1" ] && exec "$T" "$@"
mkdir -p build/tmp; O=$(mktemp -d "$DIR/build/tmp/run.XXXXXX"); export T O
one() { f="$O/${1//[:\/]/_}"; "$T" ${1/:/ } > "$f" 2>&1; echo $? > "$f.rc"; }; export -f one
printf '%s\n' $S | xargs -P 6 -I{} bash -c 'one {}'
for s in $SOLO; do one "$s"; done; bad=0
for s in $S $SOLO; do f="$O/${s//[:\/]/_}"; cat "$f"; [ "$(cat "$f.rc")" = 0 ] || { echo "^^ $s exited $(cat "$f.rc")"; bad=1; }; done
rm -rf "$O"; exit $bad
