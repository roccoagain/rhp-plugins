#!/bin/bash
# Runs every plugin's tests, one plugin after another so the CPU timings aren't skewed. Run it after changing anything in Common.
# Prints a line per plugin, and the output of any that fail.
cd "$(dirname "$0")/../.." || exit 1; BAD=0; L=$(mktemp); trap 'rm -f "$L"' EXIT
for S in */run_tests.sh; do
    P="${S%%/*}"; START=$SECONDS
    if "$S" > "$L" 2>&1; then echo "ok      $P: $(grep -c '^  ok ' "$L") checks, $((SECONDS - START)) s"
    else echo "FAILED  $P: cd $P && ./run_tests.sh"; grep -E 'FAIL|\^\^|error' "$L" || tail -20 "$L"; BAD=1; fi
done
exit $BAD
