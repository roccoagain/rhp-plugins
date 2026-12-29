#!/bin/bash
# A picture of Bellows with a demo beat playing, no DAW needed. Optional argument: a preset name.
exec "$(dirname "$0")/../Common/scripts/snapshot.sh" "$(dirname "$0")" Bellows "${1:-Start}"
