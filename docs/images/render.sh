#!/usr/bin/env bash
# Render the README enclosure images. Needs OpenSCAD 2021.01+ and a display (or xvfb-run).
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
lib="$(mktemp -d)"; trap 'rm -rf "$lib"' EXIT
# Model minus its part dispatch (which otherwise always draws the assembly).
sed '/^if (part == "base")/,$d' "$here/../../enclosure/pcb_enclosure.scad" > "$lib/enclosure_lib.scad"
r() { OPENSCADPATH="$lib" openscad -D "view=\"$1\"" --imgsize="$2" --camera="$3" $4 \
        --colorscheme=Tomorrow --projection=p -o "$here/$5" "$here/readme_views.scad"; }
r exterior 800,1000 0,0,0,72,0,32,0   "--viewall --autocenter" enclosure-exterior.png
r cutaway  800,1000 0,0,0,72,0,32,0   "--viewall --autocenter" enclosure-cutaway.png
r pcb      1000,750 0,0,4,42,0,200,165 ""                      enclosure-pcb.png
