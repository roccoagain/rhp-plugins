#!/bin/bash
# Builds, then runs the test sections side by side. CPU timing and the window run alone afterwards.
# Optional argument: one section (sound presets saved window cpu). The window's pictures go to build/tmp.
exec "$(dirname "$0")/../Common/scripts/run_tests.sh" "$(dirname "$0")" Flint "sound presets saved" "window cpu" "$@"
