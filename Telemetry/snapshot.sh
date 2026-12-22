#!/bin/bash
# A picture of Telemetry with demo music playing, no DAW needed. Optional argument: a sound file to play instead.
exec "$(dirname "$0")/../Common/scripts/snapshot.sh" "$(dirname "$0")" Telemetry "$@"
