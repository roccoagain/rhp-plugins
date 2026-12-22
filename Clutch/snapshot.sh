#!/bin/bash
# Pictures of Clutch with a demo beat playing, no DAW needed. Optional argument: a preset name.
exec "$(dirname "$0")/../Common/scripts/snapshot.sh" "$(dirname "$0")" Clutch "${1:-Glitch Bar A}"
