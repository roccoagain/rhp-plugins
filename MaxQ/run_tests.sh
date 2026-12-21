#!/bin/bash
# Builds, then runs independent sections side by side (up to 6 at once); CPU timing and the window run alone afterwards so they aren't skewed.
# Optional: one section to run alone. Window pictures go to build/tmp/window, or: ./run_tests.sh plugin <folder>
exec "$(dirname "$0")/../Common/scripts/run_tests.sh" "$(dirname "$0")" MaxQ \
    "assistant0 assistant1 assistant2 limiter96 limiter48 limiter44 robust192 robust96 robust48 robust44 transparency processing same new presets meter quality" "cpu plugin:$(cd "$(dirname "$0")" && pwd)/build/tmp/window" "$@"
