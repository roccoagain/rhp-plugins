#!/bin/bash
# Build and install the Audio Unit and VST3 for this user.
exec "$(dirname "$0")/../Common/scripts/install.sh" "$(dirname "$0")" Flint AU VST3
