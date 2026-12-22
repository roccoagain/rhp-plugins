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
    FOUND=("build/${T}_artefacts/Release/$F"/*."$EXT"); SRC="${FOUND[0]}"
    # Without this, an empty name would make DST the whole plug-ins folder.
    [ -d "$SRC" ] || { echo "Nothing to install: no .$EXT in $DIR/build/${T}_artefacts/Release/$F. Is build/ set up as Release? If not, delete it and try again."; exit 1; }
    NAME="$(basename "$SRC")"; DST="$P/$TO/$NAME"; mkdir -p "$P/$TO"
    # Copied and signed next to the old one first, so the old one stays if anything goes wrong.
    NEW="$(mktemp -d "$P/$TO/.installing.XXXXXX")"; trap 'rm -rf "$NEW"' EXIT
    ditto "$SRC" "$NEW/$NAME"; codesign --force --sign - "$NEW/$NAME"
    rm -rf "$DST"; mv "$NEW/$NAME" "$DST"; rm -rf "$NEW"; touch "$DST"; echo "Installed $DST"
done
