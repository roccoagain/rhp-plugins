#!/bin/bash
# Pictures of Max Q with demo music playing, no DAW needed. They open when done.
# ./snapshot.sh                     main screen
# ./snapshot.sh "Hard Clip"         main screen with that preset ("all" for every preset)
# ./snapshot.sh "Hard Clip" Clipper one details page ("all" for every page)
exec "$(dirname "$0")/../Common/scripts/snapshot.sh" "$(dirname "$0")" MaxQ "${1:-Everything}" "${2:-main}"
