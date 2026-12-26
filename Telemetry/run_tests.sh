#!/bin/bash
# Builds, then runs the test sections side by side. CPU timing and the window run alone afterwards.
# Optional argument: one section (loudness peak plugin start tempo hits key follow listening window cpu).
exec "$(dirname "$0")/../Common/scripts/run_tests.sh" "$(dirname "$0")" Telemetry "loudness peak plugin start tempo hits key follow listening" "window cpu" "$@"
