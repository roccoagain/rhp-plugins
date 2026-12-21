#!/bin/bash
# Rebuilds every plugin and takes a picture of each window, to see a change to Common/UI everywhere at once.
# Pictures go to Common/Previews and open when done. QUIET=1 does not open them.
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; OUT="${OUT:-$ROOT/Common/Previews}"; mkdir -p "$OUT"; cd "$ROOT"
export CMAKE_BUILD_PARALLEL_LEVEL=$(( $(sysctl -n hw.ncpu) / 4 + 1 ))   # the plugins build side by side, so each takes a share of the cores
L=$(mktemp -d); for S in */snapshot.sh; do P="${S%%/*}"; ( OUT="$OUT" QUIET=1 "$S" > "$L/$P" 2>&1; echo $? > "$L/$P.rc" ) & done; wait
BAD=0; for F in "$L"/*.rc; do P="$(basename "$F" .rc)"; if [ "$(cat "$F")" = 0 ] && grep -q '\.png$' "$L/$P"; then grep '\.png$' "$L/$P"; else echo "FAILED $P: cd $P && ./snapshot.sh"; tail -5 "$L/$P"; BAD=1; fi; done
[ -n "$QUIET" ] || grep -h '\.png$' "$L"/* | tr '\n' '\0' | xargs -0 open; rm -rf "$L"; exit $BAD
