#!/bin/bash
# Builds, then runs the test sections side by side. CPU timing and the window run alone afterwards.
# Optional argument: one section (engine bands sound match plugin saved presets window cpu).
exec "$(dirname "$0")/../Common/scripts/run_tests.sh" "$(dirname "$0")" Damper "engine bands sound match plugin saved presets" "window cpu" "$@"
