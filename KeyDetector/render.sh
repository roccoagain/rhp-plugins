#!/bin/bash
# Plays a sound file through Key Detector and reports what changed. Run with no arguments for usage.
exec "$(dirname "$0")/../Common/scripts/render.sh" "$(dirname "$0")" KeyDetector "$@"
