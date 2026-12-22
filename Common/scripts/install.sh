#!/bin/bash
# Builds a plugin and installs it for this user, ad-hoc signed.
# Usage: install.sh <plugin folder> <CMake target> <format>...   e.g. install.sh DeadTime DeadTime AU VST3
set -e
DIR="$(cd "$1" && pwd)"; T="$2"; shift 2; cd "$DIR"
[ -f build/build.ninja ] || cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build --target $(printf "${T}_%s " "$@")
P="$HOME/Library/Audio/Plug-Ins"
for F in "$@"; do
    case "$F" in AU) EXT=component; TO=Components ;; VST3) EXT=vst3; TO=VST3 ;; *) echo "Unknown format $F"; exit 1 ;; esac
    SRC=$(ls -d build/${T}_artefacts/Release/$F/*.$EXT | head -1); DST="$P/$TO/$(basename "$SRC")"
    rm -rf "$DST"; mkdir -p "$P/$TO"; ditto "$SRC" "$DST"; codesign --force --sign - "$DST"; touch "$DST"; echo "Installed $DST"
done
