#!/bin/bash
# A picture of Pitch Editor with a made-up singer, no DAW needed. Optional argument: a recording to show instead.
exec "$(dirname "$0")/../Common/scripts/snapshot.sh" "$(dirname "$0")" PitchEditor "$@"
