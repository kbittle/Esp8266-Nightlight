# Round PCB Nightlight Enclosure — Design Notes

Context file for working on `pcb_enclosure.scad` (OpenSCAD). Drop this next to the
`.scad` file (or merge it into `CLAUDE.md`) so a fresh Claude Code session knows what
the model is, why it is built the way it is, and how to verify changes.

## 1. What this is

A 3D-printable nightlight built around a custom 50 mm round PCB (EasyEDA project
"PCB1", Gerbers exported 2026-11-13). Everything is one parametric file,
`pcb_enclosure.scad`, selected with the `part` variable. All dimensions are mm.

From bottom to top the lamp is:

| # | Part | Colour plan | Purpose |
|---|------|-------------|---------|
| 1 | `base` | colour 2 | Floor, thick wall, 3 PCB standoffs, USB-C window, 5 button holes, rounded bottom edge |
| 2 | `lid` | colour 2 | Top plate of the "bottom case": 52 mm opening, bayonet ring for the tube, 3 screw posts on arms |
| 3 | `plungers` (x5) | colour 1 | Printed pushers that carry finger force through the thick wall to the side-actuated switches |
| 4 | `tube` | colour 1 | Thin-walled (0.8 mm), 100 mm tall light diffuser; twist-locks to lid and cap |
| 5 | `cap` | colour 2 | Rounded top cap; spigot twist-locks into the tube; recess for the folding handle |
| 6 | `handle` | colour 2 | Fold-flat loop handle, hinged on two pins |
| 7 | `pin` (x2) | colour 2 | Short press-fit hinge pins |

Overall assembled height is about 131.5 mm (base 13.5 + lid 2 + tube 100 + cap 16), diameter 72 mm.

Hard requirements from the user (do not regress these):

- Outer diameter **72 mm** for base, lid, tube and cap (all flush).
- **52 mm** hole through the lid top (the PCB's sensor side faces the tube through it).
- The tube and the cases must attach **without glue or screws** (bayonet twist-lock). The only screws are the 3 M2 PCB-mounting screws between base and lid.
- Two-colour printing: colour 1 = diffuser tube + button pushers, colour 2 = everything else.
- Diffuser is thin so light shines through PLA (it was too dim at 1.2 mm).
- Hinged handle that folds flat over the top of the cap.
- Base bottom edge softly rounded.

## 2. Source data (from the Gerber zip)

Files used: `Gerber_BoardOutlineLayer.GKO`, drill files (`Drill_PTH_Through.DRL`,
`Drill_NPTH_Through.DRL`), top/bottom silkscreen and solder-mask layers, and the
document layer. The Gerber centre is X=25, Y=25; all coordinates in the SCAD file are
relative to that centre, +Y up, **as seen from the Gerber top side**.

Facts extracted:

- Board outline: 50 mm diameter circle. Thickness is **not** in the Gerbers — assumed 1.6 mm (`pcb_t`).
- 3 x 2 mm plated mounting holes, all on a 22.5 mm radius, with 4.1 mm pad/mask rings:
  `(10.052, -20.301)`, `(19.958, -10.522)`, `(-15.983, 15.894)`.
- USB-C receptacle (top side), front-face centre `(18.14, -18.485)`, facing -45 deg. It
  overhangs the board edge by ~0.9 mm; front face is 9.0 mm wide. Two flanking 2 mm
  holes are its shell tabs / the mounting holes above.
- 5 side-actuated tactile switches SW1..SW5 on the top side near the edge, actuators
  pointing radially outward at 30, 45, 60, 220.3 and 234.2 deg (radius ~23.2 mm for the
  body; actuator tips ~24.4 mm per the document layer).
- U1 is a 2.54 mm-pitch castellated module (ESP32-C3 SuperMini-like) on the top side,
  footprint x 1.58..22.68, y 17.13..33.13 (Gerber coords). Assumed ~5 mm tall.
- Bottom side carries 10 small 6-pad ICs (U16..U25): a ring of 8 at r ~ 17-18 mm plus
  2 near the centre. These are what the lamp is meant to light up through the opening.

## 3. Coordinate conventions and the PCB flip

The PCB is mounted **flipped**: Gerber BOTTOM faces up (toward the lid opening and the
tube), Gerber TOP (U1, USB-C, switches) faces down into the base.

The flip is done once at the top of the file about the X axis: `fp(p) = [x, -y]` and
`fa(a) = -a`. The raw data lives in `*_src` variables, and the working variables
(`mount_holes`, `usb_front`, `usb_ang`, `btn_angles`) are the flipped versions.
Everything else in the file uses the flipped (enclosure) frame. Do not re-flip.

Z stack (base floor at z = 0), with the current defaults:

| Level | z (mm) | Notes |
|-------|--------|-------|
| floor top | 2.4 | `floor_t` |
| PCB underside | 9.4 | `z_pcb_bot = floor_t + under_clear` (7.0 mm for U1/USB-C/switches below the board) |
| PCB top | 11.0 | `z_pcb_top` |
| base wall top / lid underside | 13.5 | `z_wall_top = z_pcb_top + top_clear` (2.5 mm above the board for the sensors) |
| lid plate top | 15.5 | `z_lid_top = z_wall_top + lid_t` |
| tube top / cap seat | 115.5 | `z_tube_top = z_lid_top + tube_h` |
| cap top | 131.5 | `cap_h = 16` |

Radii: PCB r = 25, cavity `inner_r = 27.3` (= 25 + `fit_clear`), outer r = 36. The wall
is therefore ~8.7 mm thick; this is intentional (see decisions).

## 4. Part-by-part design

### Base
- `base_outer()` is a `rotate_extrude` of a polygon: a flat bottom, a 45-degree skirt
  (`bevel_h` = 3) and an 8 mm radius arc (`bevel_r`) up to the vertical wall. The 45 degree
  skirt limits overhang so it prints upright with no supports. Flat bottom radius ~30 mm.
- 3 standoffs (`boss_d` 4.6) rise from z = 0 to `z_pcb_bot` under the PCB holes. Each has
  a 1.7 mm pilot hole (`pilot_d`, 6 mm deep, from the top) for M2 self-tapping screws
  (use 3.2 for heat-set inserts).
- USB-C window: `usb_cut()`, 12.6 x 7.0 mm, centred on the connector at `usb_zc` below
  the PCB, starts inside the cavity (-1.8 mm) so the overhanging connector corners clear
  the wall, and runs out through the full wall. Generous so overmoulded plugs fit.
- Button holes: radial, 3.6 mm diameter, centred at `z_btn`, through the full wall.
- A groove in the wall top (r `lip_r_in - lip_gap` .. `lip_r_out + lip_gap`) receives the
  lid's locating lip.

### Lid
- Plate (2 mm) with the 52 mm opening, a downward locating lip that sits in the base groove,
  and a 6 mm tall bayonet ring (`bay_ring(lid_ring_h)`) rising from the top face.
- 3 screw posts (4.0 mm) hang below the plate and rest on the PCB's mounting-hole pads.
  Because the 52 mm opening removes the plate under them, each post is tied to the outer
  ring by a stadium-shaped arm (`tab_w` 7). **The arms and posts are added after the opening
  is cut**; if you reorder this the posts float.
- Screws enter from the top: M2 x ~12, heads in 4.4 mm recesses in the arms (inside the
  opening), through post + PCB, into the base standoffs. The underside of the base is clean.
- Alignment notches on the plate rim at 0 deg ("open") and `-run_deg` ("lock").

### Buttons (`plunger`)
- The switches are side-actuated and sit at board level, but the wall is thick, so a pusher
  (3.2 mm pin through the 3.6 mm hole, 5.0 mm flange against the inner wall, sticks out
  `plunger_out` = 1.0 mm) transmits the press.
- `z_btn = z_pcb_bot - plunger_d/2`: top of the pusher is level with the PCB underside
  (user-specified; the hole centre is aligned so).
- `btn_gap` = 1.5 mm is the radial space between the PCB edge and the pusher flange. It was
  0.1 mm originally and all buttons were pressed when the PCB was installed, so the cavity
  was widened (`fit_clear = btn_gap + flange_t`). Raise `btn_gap` if buttons still feel pressed.

### Tube (diffuser)
- 72 mm OD, `tube_wall` = 0.8 mm (two 0.4 mm perimeters), 100 mm tall (`tube_h`). Was 1.2 mm
  and too dim; going to 0.6 mm needs the slicer line width set to 0.6.
- Print in natural/translucent or white PLA, upright.
- 3 inward lugs at each end (`lug_w` 5, `lug_h` 2.4, `lug_depth` 1.0, centred `lug_c` = 2.4 mm
  from the end), angles 0/120/240.
- Index notch 0.25 mm deep on the outside at each end, in line with a lug.

### Bayonet twist-lock (the no-glue, no-screw attachment)
- `bay_ring(h)` generates a 3 mm thick ring (`ring_wall`) with 3 L-slots: a vertical entry
  from the free edge, then a circumferential run of `run_arc` = 12 mm (~20 deg, `run_deg`).
  The same module is used for the lid ring (free edge up) and the cap spigot (mirrored in Z,
  free edge down).
- Slot is `lug_h + slot_ax` tall (2.8) and `lug_w + slot_tan` wide (5.8), `slot_gd` = 1.2 deep
  (lug tip clearance 0.4). Ring OD = `tube_id - 0.4` (0.2 mm radial clearance).
- Detent bump (`bump_h` 0.4) on the far wall of each run gives a click, interference 0.1-0.3 mm.
  Tune `bump_h`, `slot_ax`, `slot_tan` if it is too tight or loose on a given printer.
- Handedness is deliberate and opposite at the two ends: tube locks to the lid clockwise
  (seen from above), cap locks to the tube counter-clockwise. Unscrewing the cap (clockwise)
  can therefore never loosen the tube from the lid. To remove: twist cap clockwise, then
  twist tube (with or without cap) counter-clockwise.
- In `assembly` the tube is drawn rotated `-run_deg` (the locked position); the cap is at 0.
- Rectangular slots / lugs are used on purpose. Chamfered versions were considered and
  rejected because the load direction differs at the lid and cap interfaces. The only overhangs
  are about 1 mm slot roofs, which print fine.

### Cap
- `cap_outer()`: rotate-extruded cylinder (r 36, `cap_h` 16) with an 8 mm top-edge fillet,
  hollow underneath (ceiling at `cap_h - cap_top_t` = 5), with a 6 mm bayonet spigot below.
- Handle recess in the flat top (x from `hinge_x - (handle_t/2 + gap)` to `hinge_x + handle_l + 0.5`),
  plus a 14 mm thumb notch at the far end.
- Hinge bore: one 4.2 mm hole straight through the cap along Y at (`hinge_x`, `hinge_z`);
  counterbores let the pin heads sit flush. `pin_y_exit` is computed from the fillet geometry
  (`cap_r_at()`), so changing `cap_h`, `cap_fillet` or `handle_t` moves the pin automatically.
- Rim notches at 0 and `-run_deg`.
- Print open-side down (spigot on the bed). The wide flat ceiling bridges; use supports/bridging
  settings if it sags.

### Handle and hinge
- `handle_t` = 8, 26 x 26 mm plan, finger window, rounded far end, cylindrical knuckle at the
  hinge axis. `handle_angle` previews it (0 folded, 90 upright).
- Folded, it lies flush in the cap recess; upright it stops against the recess back wall at
  roughly 95-100 deg.
- Hinge pins: two identical `hinge_pin()`s, 4.0 mm shaft, 7.0 mm head, ~23 mm long, with a
  0.8 mm grip barb (`pin_barb_d` 4.5) that press-fits in the cap bore. Each pin enters from
  its side of the cap and ends in a blind 4.5 mm deep socket in the handle end. Print them lying flat.

## 5. Print plates

Set `part` at the top of the file (or pass `-D 'part="..."'`):

| `part` | Contents |
|--------|----------|
| `assembly` | Everything in place, with a quarter cutaway and PCB ghost (preview only) |
| `base`, `lid`, `tube`, `cap`, `handle`, `pin`, `plungers` | Single part in print orientation |
| `printc1` | Colour 1 plate: tube + 5 pushers (about 72 x 84 mm, 100 mm tall) |
| `printc2` | Colour 2 plate: base, lid, cap, handle, 2 pins (about 228 x 120 mm) |
| `print` | Every part on one plate |

Print orientations: base upright; lid flipped (plate top face down, ring pointing down — the
ring height equals `lid_ring_h` so nothing floats); cap open side down; tube upright; handle
flat; pusher on its flange; pins lying flat.

## 6. How to build and verify

OpenSCAD 2021.01 is enough (uses `rotate_extrude(angle=)` and list comprehensions).

```bash
# validity check: expect "Simple: yes" for every part
for p in base lid tube cap handle pin plungers printc1 printc2; do
  openscad -D "part=\"$p\"" -o /tmp/$p.stl pcb_enclosure.scad 2>&1 | grep -E "WARN|ERR|Simple"
done

# preview image (headless)
xvfb-run -a openscad -D 'part="assembly"' --imgsize=900,900 \
  --camera=0,0,60,65,0,35,420 -o assembly.png pcb_enclosure.scad
```

Fit checks that were used (copy everything above `if (part == "base")` into a `lib.scad`,
then `include <lib.scad>` and `part="x";` in a test file). An empty intersection means no
collision; OpenSCAD prints "empty" and writes no STL. Offset parts 0.02 mm apart where they
share a face, otherwise a touching face gives a false positive.

- Tube vs lid at entry (`rotate 0`) and lock (`rotate -run_deg`): expect empty.
- Cap vs tube at entry (`cap rotated -run_deg`) and lock (`cap rotate 0`, tube at `-run_deg`): expect empty.
- Same with the moving part lifted 0.5 mm at the lock position: expect overlap (it is held).
  Lifted 3 mm at the entry position: expect empty (it comes off).
- Mid-run overlap of a few mm^3 is the detent bump; that is intended.
- Handle vs cap at hinge angles 0, 30, 60, 90: expect empty; ~100 deg overlaps (the stop).
- Pins vs handle sockets: expect empty at all angles. Pins vs cap: only the barb overlaps (press fit).

## 7. Assumptions and open items (check against the real hardware)

- PCB thickness 1.6 mm (not in the Gerbers).
- Heights are guesses: U1 ~5 mm, USB-C 3.3 mm, bottom-side parts ~1.2 mm, hence `under_clear` 7.0
  and `top_clear` 2.5.
- Switch actuator height/reach is unknown. The pushers are positioned at board underside level
  with a 1.5 mm radial gap (`btn_gap`); the user reported all buttons were pressed when the gap
  was ~0.1 mm. If the pushers do not reach the actuators, or still press them, tune `btn_gap`,
  `btn_z_off`, `plunger_out`, `btn_tip_r`.
- The 7 mm of space below the PCB and 52 mm lid opening are fixed by the user's intent; the
  opening exposes the sensor side to the tube.
- Pin/bore tolerances (`pin_bore_clear` 0.2, barb +0.5) and bayonet clearances are untested on
  a real printer. Adjust per printer.
- Not printed or physically tested as of this writing.

## 8. Design history and the reasons behind it (so it does not get "fixed" backwards)

1. Started as a simple 55 mm round case; then grown to 72 mm OD with a 52 mm lid hole and a 57 mm
   x 6 mm collar for a diffuser. The collar was later **removed** and replaced by a bayonet
   ring when the tube was widened to 72 mm to match the base.
2. PCB was flipped (sensor side up, components down) at the user's request ("PCB is upside
   down"). That is why the screws now come from the top and the standoffs are 7 mm tall.
3. Buttons: first at +1.5 mm above the board, then "level with the PCB", then moved down so the
   pusher top equals the PCB underside. They were all depressed when the PCB went in, so the
   radial gap was opened up (`btn_gap`). The wall is therefore thicker than needed; this was
   accepted rather than hollowing it.
4. Attachment: a plain locating ring was replaced by the 3-lug bayonet (no glue, no screws).
   Opposite twist directions at each end are intentional.
5. Hinge pin: a single 2.4 mm x 47 mm printed pin **broke on installation**. Replaced by two
   short 4 mm pins plus a thicker handle (5 to 8 mm) and deeper recess. Do not go back to a
   long thin pin; a 1.75 mm filament pin is a possible fallback.
6. Diffuser wall 1.2 to 0.8 mm because light barely passed through PLA. Tube height 70 to 100 mm.
7. Base bottom edge rounded with a 45-degree skirt so it prints without supports.

## 9. Ideas not done

- Hollow out the thick base wall (only a thin skin plus ribs near the buttons) to save plastic.
- A stop or detent to hold the handle upright.
- An optional LED/PCB retention clip, or a diffuser insert.
- Counterbore the button holes if the 8.7 mm deep pusher holes bind.
