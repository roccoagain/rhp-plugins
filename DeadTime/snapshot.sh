#!/bin/bash
# Pictures of Dead Time with a demo beat playing, no DAW needed. Optional argument: a preset name.
exec "$(dirname "$0")/../Common/scripts/snapshot.sh" "$(dirname "$0")" DeadTime "${1:-Glitch Bar A}"
