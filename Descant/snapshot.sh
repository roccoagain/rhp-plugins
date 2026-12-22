#!/bin/bash
# A picture of Descant with a made-up singer, no DAW needed. Optional argument: a preset name.
exec "$(dirname "$0")/../Common/scripts/snapshot.sh" "$(dirname "$0")" Descant "${1:-Third up}"
