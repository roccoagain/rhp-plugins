#!/bin/bash
# Build and install the Audio Unit for this user.
exec "$(dirname "$0")/../Common/scripts/install.sh" "$(dirname "$0")" KeyDetector AU
