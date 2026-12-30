#!/bin/bash
# A picture of Bokeh with a demo beat playing, no DAW needed. Optional argument: a preset name.
exec "$(dirname "$0")/../Common/scripts/snapshot.sh" "$(dirname "$0")" Bokeh "${1:-Start}"
