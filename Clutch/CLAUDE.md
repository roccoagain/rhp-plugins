# Clutch
Called Dead Time until 0.1.1. The codes `Dtme`/`Dtm1` and the state name `DEADTIME` stay, because saved projects need them.

- Keep everything in this folder: previews in `Previews/`, render output in `Renders/`, temporary files in `build/tmp/`. Only an approved install goes elsewhere.
- `Source/Curve.h` and `Source/Engine.h` are free of JUCE. Built-in presets are in `Source/Presets.cpp`.
- A time curve stores how far back to play from, in loops, so changing a pattern's length keeps its speeds. Speed = 1 - slope.
- One instance holds eight patterns, and the `pattern` parameter picks the one that plays and shows. The knobs are shared by all of them. Presets and undo must not move that parameter, or they would fight the user's automation. In saved projects every used pattern is a `PATTERN`: the first has no `slot`, as before 0.2.
