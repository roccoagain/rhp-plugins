# Dead Time
- Keep everything in this folder: previews in `Previews/`, render output in `Renders/`, code backups in `Backup/`, temporary files in `build/tmp/`. Only an approved install goes elsewhere.
- `Source/Curve.h` and `Source/Engine.h` are free of JUCE. Built-in presets are in `Source/Presets.cpp`.
- A time curve stores how far back to play from, in loops, so changing a pattern's length keeps its speeds. Speed = 1 - slope.
