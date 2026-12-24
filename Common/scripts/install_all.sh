#!/bin/bash
# Installs every plugin with its own install.sh, one after another. Close your DAW first, or restart it afterwards.
cd "$(dirname "$0")/../.." || exit 1
set -o pipefail
BAD=0; LOG="$(mktemp)"; trap 'rm -f "$LOG"' EXIT
[ -t 1 ] && LIVE=1 || LIVE=
echo "Building the plugins. The first time takes several minutes."

# Shows Ninja's count, such as [12/345], on one line that keeps changing. Only in a terminal.
progress() {
    while IFS= read -r LINE; do
        if [ "$LIVE" ] && [[ "$LINE" =~ ^\[[0-9]+/[0-9]+\] ]]; then printf '\r\033[K%s %s' "$1" "${BASH_REMATCH[0]}"; fi
    done
    [ -z "$LIVE" ] || printf '\r\033[K'
}

for S in */install.sh; do
    NAME="${S%%/*}"
    if [ "$LIVE" ]; then printf '%s: preparing' "$NAME"; else echo "Building $NAME"; fi
    if "$S" 2>&1 | tee "$LOG" | progress "$NAME"; then grep Installed "$LOG"; else echo "FAILED $NAME"; tail -20 "$LOG"; BAD=1; fi
done
exit $BAD
