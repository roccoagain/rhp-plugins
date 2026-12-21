#!/bin/bash
# Turns the pinned-specimen photo into the light map the plugin draws from: blue glows cyan, the black wings keep their faint streaks, and the outline is white.
set -e; cd "$(dirname "$0")"; mkdir -p ../build/tmp; T=$(mktemp -d "$PWD/../build/tmp/art.XXXXXX"); export MAGICK_TEMPORARY_PATH="$T"; trap 'rm -rf "$T"' EXIT
# Centred so the whole butterfly fits a circle.
magick Ulysses/shutterstock-302952341-huge-licensed-scaled-1024x924.jpg -background white -gravity NorthWest -splice 0x110 -gravity SouthEast -splice 0x60 -gravity NorthWest -crop 1000x1000+11+8 +repage -background white -extent 1000x1000 "$T/a.png"
magick "$T/a.png" -channel R -separate +channel "$T/r.png"; magick "$T/a.png" -channel B -separate +channel "$T/b.png"; magick "$T/a.png" -colorspace Gray "$T/l.png"
magick "$T/r.png" -level 45%,92% -negate "$T/mask.png"
magick "$T/mask.png" \( +clone -morphology Erode Disk:3.5 \) -compose MinusSrc -composite -evaluate multiply 0.95 "$T/edge.png"
magick "$T/r.png" -level 6%,36% -evaluate multiply 0.5 -evaluate add 9% "$T/dark.png"
magick -size 1000x1000 xc:black -fill white -draw 'ellipse 501,440 22,102 0,360' -draw 'ellipse 501,336 26,22 0,360' -blur 0x4 "$T/bodymask.png"
magick "$T/l.png" -level 2%,34% -evaluate multiply 0.75 -evaluate add 22% "$T/bodymask.png" -compose Multiply -composite "$T/body.png"
magick "$T/b.png" "$T/r.png" -compose MinusSrc -composite -level 12%,60% "$T/bluemask.png"
magick "$T/a.png" -channel G -separate +channel -level 22%,78% "$T/bluemask.png" -compose Multiply -composite "$T/blue.png"
magick "$T/dark.png" "$T/edge.png" -compose Lighten -composite "$T/body.png" -compose Lighten -composite "$T/mask.png" -compose Multiply -composite "$T/white.png"
magick "$T/white.png" \( "$T/bluemask.png" -negate \) -compose Multiply -composite "$T/edge.png" -compose Lighten -composite "$T/white.png"
magick "$T/white.png" "$T/blue.png" -compose Lighten -composite "$T/mask.png" -compose Multiply -composite "$T/cyan.png"
magick "$T/white.png" "$T/cyan.png" "$T/cyan.png" -set colorspace sRGB -combine -filter Box -resize 500x500 -depth 8 -strip PNG24:ulysses.png
