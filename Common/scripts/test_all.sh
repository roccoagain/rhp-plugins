#!/bin/bash
# Runs every plugin's tests. Run it after changing anything in Common.
# Prints a line per plugin, and the output of any that fail.
# Builds three plugins at a time; the tests themselves run one plugin after another so the CPU timings aren't skewed.
cd "$(dirname "$0")/../.." || exit 1; BAD=0; L=$(mktemp); trap 'rm -f "$L"' EXIT
build() {
    cd "$1" || exit 1; T=$(sed -n 's/.*run_tests\.sh" "$(dirname "$0")" \([A-Za-z]*\).*/\1/p' run_tests.sh | head -1)
    [ -f build/build.ninja ] || cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON > /dev/null
    cmake --build build --target "${T}Tests" -j 4 > build/build.log 2>&1
}
export -f build
# A build that fails here fails again below, where it is reported.
printf '%s\n' */run_tests.sh | sed 's|/.*||' | xargs -P 3 -I{} bash -c 'build {}' || true
for S in */run_tests.sh; do
    P="${S%%/*}"; START=$SECONDS
    if "$S" > "$L" 2>&1; then echo "ok      $P: $(grep -c '^  ok ' "$L") checks, $((SECONDS - START)) s"
    else echo "FAILED  $P: cd $P && ./run_tests.sh"; grep -E 'FAIL|\^\^|error' "$L" || tail -20 "$L"; BAD=1; fi
done
exit $BAD
