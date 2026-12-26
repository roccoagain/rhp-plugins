#!/bin/bash
# Builds, then runs independent sections side by side (up to 6 at once). CPU timing runs alone afterwards so it isn't skewed.
# Optional argument: one section (curves engine lows restarts slots position presets sound plugin saved cpu), e.g. ./run_tests.sh sound 1/4
exec "$(dirname "$0")/../Common/scripts/run_tests.sh" "$(dirname "$0")" Clutch \
    "curves engine lows restarts slots plugin saved presets position:0/3 position:1/3 position:2/3 sound:0/5 sound:1/5 sound:2/5 sound:3/5 sound:4/5" "cpu" "$@"
