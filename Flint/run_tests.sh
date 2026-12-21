#!/bin/bash
# Builds and runs the tests. Optional: where to put the window pictures, e.g. ./run_tests.sh Previews/Flint.png
exec "$(dirname "$0")/../Common/scripts/run_tests.sh" "$(dirname "$0")" Flint "" "" "${1:-$(cd "$(dirname "$0")" && pwd)/build/tmp/window.png}"
