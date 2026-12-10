// =====================================================================
//  Round PCB enclosure  (EasyEDA "PCB1", 50 mm disc)
//  Dimensions were taken from the Gerber / drill files.
//
//  The PCB is mounted FLIPPED: its Gerber BOTTOM side (the ring of
//  sensors U16..U25) faces up toward the opening in the lid, and its
//  Gerber TOP side (U1 module, USB-C, buttons) faces down into the base.
//
//  Parts:   base     - floor, wall, PCB standoffs, USB-C window, button holes
//           lid      - top plate with 52 mm opening, tube locating ring, screw posts
//           plungers - 5 small printed button pushers (print separately)
//           tube     - thin-walled light-emitting cylinder (sits on the lid)
//           cap      - rounded top cap (different colour), plugs into the tube
//           handle   - fold-flat handle
//           pin      - 2 printed hinge pins for the handle (press-fit, no glue)
//
//  NO GLUE / SCREWS between the light tube and the cases: both ends of the
//  tube twist-lock (3-lug bayonet) onto the lid and the cap.
//    Tube -> lid : push the tube down with its marks lined up with the
//                  "open" notch on the lid rim, then twist it CLOCKWISE
//                  (seen from above) until the marks meet the "lock" notch.
//    Cap  -> tube: line the cap's "open" notch up with the tube mark, push
//                  down, twist the cap COUNTER-CLOCKWISE to the "lock" notch.
//  The two twists are opposite, so unscrewing the cap can never loosen the
//  tube from the lid. A small detent bump gives a click at each lock.
//  (The M2 screws that hold the PCB between base and lid are unchanged.)
//
//  Assembly: PCB sits on 3 standoffs. Three M2 screws go DOWN from the top
//  (heads sit on the lid arms, inside the lid opening), through the lid posts and
//  the PCB's 2 mm mounting holes, and thread into the base standoffs.
//  (M2 x 12 mm. Or use M2 heat-set inserts in the standoffs: pilot_d = 3.2.)
//
//  Change `part` below:
//    "assembly" | "base" | "lid" | "plungers" | "tube" | "cap" | "handle" | "pin"
//    "print"   - every part on one plate (single colour)
//    "printc1" - two-colour print, plate 1: light tube + button pushers
//    "printc2" - two-colour print, plate 2: base, lid, cap, handle, hinge pin
// =====================================================================

part = "assembly";

show_pcb_ghost = true;   // translucent PCB + key parts in "assembly" view
cutaway        = true;   // assembly view only: slice away a quarter
handle_angle   = 0;      // assembly view: 0 = folded flat, 90 = upright

$fn = 96;

// ------------------------- PCB (from Gerber) -------------------------
// Source coordinates are relative to the board centre, +Y up, viewed from
// the Gerber TOP side (Gerber centre was X=25, Y=25).
// The board is then turned over about the X axis (Y -> -Y, angles negated),
// so everything below is in the enclosure's frame.
pcb_d  = 50;        // board outline diameter (GKO layer)
pcb_t  = 1.6;       // ASSUMED thickness - check your fab order

function fp(p) = [p[0], -p[1]];   // flip a point
function fa(a) = -a;              // flip an angle

mount_holes_src = [[ 10.052, -20.301],     // 2 mm plated holes, all at r = 22.5
                   [ 19.958, -10.522],
                   [-15.983,  15.894]];
usb_front_src   = [18.14, -18.485];        // USB-C front-face centre
usb_ang_src     = -45;                     // direction the port faces
btn_angles_src  = [30, 45, 60, 220.3, 234.2];   // SW1..SW5 around the centre

mount_holes = [for (p = mount_holes_src) fp(p)];
usb_front   = fp(usb_front_src);
usb_ang     = fa(usb_ang_src);
btn_angles  = [for (a = btn_angles_src) fa(a)];

usb_body_w  = 9.0;                // receptacle width
usb_body_h  = 3.3;                // receptacle height (hangs BELOW the board now)
usb_zc      = usb_body_h/2;       // opening centre, distance below the PCB

btn_tip_r   = 24.4;               // actuator tips sit ~0.6 mm inside the board edge
btn_z_off   = 0;                  // extra height tweak for the buttons (+ = up, - = down)

// --------------------------- Enclosure -------------------------------
btn_gap     = 1.5;   // radial space between the PCB edge and the button pushers' flange
flange_t    = 0.8;   // pusher flange thickness (sits against the inner wall)
fit_clear   = btn_gap + flange_t;   // radial gap between PCB edge and wall
outer_d     = 72;    // overall outer diameter (wall thickness is derived)
floor_t     = 2.4;   // base floor thickness
under_clear = 7.0;   // floor to PCB underside: U1 module, USB-C, switches live here
top_clear   = 2.5;   // PCB top surface to underside of lid (sensors ~1.2 mm tall)
lid_t       = 2.0;   // lid plate thickness
lip_h       = 1.0;   // locating lip height (sits in a groove in the wall top)
lip_t       = 1.4;   // locating lip width
lip_gap     = 0.2;   // clearance lip <-> groove (each side)

// Lid opening
lid_hole_d  = 52;    // hole through the lid
tab_w       = 7;     // width of the arms that tie each screw post to the lid ring

// Screws (M2)
screw_clear_d = 2.4; // clearance hole through lid arm + post
cbore_d       = 4.4; // screw head recess in the lid arm
cbore_h       = 1.2;
boss_d        = 4.6; // standoff diameter (fits inside the 4.1 mm pad ring)
boss_pilot_h  = 6;   // depth of the pilot hole in the standoff
post_d        = 4.0; // lid post diameter
pilot_d       = 1.7; // standoff pilot hole (self-tapping M2). 3.2 for inserts

// USB-C window (generous so overmoulded plugs fit)
usb_win_w   = 12.6;
usb_win_h   = 7.0;

// Buttons
btn_hole_d   = 3.6;
plunger_d    = 3.2;
plunger_out  = 1.0;               // how far the pusher sticks out of the wall
flange_d     = 5.0;

// ---------------------- derived dimensions ---------------------------
inner_r    = pcb_d/2 + fit_clear;
outer_r    = outer_d/2;
wall       = outer_r - inner_r;       // thick, since the cavity hugs the PCB
lip_r_in   = inner_r + 1.7;           // lip / groove radial position
lip_r_out  = lip_r_in + lip_t;
z_pcb_bot  = floor_t + under_clear;
z_pcb_top  = z_pcb_bot + pcb_t;
z_wall_top = z_pcb_top + top_clear;
z_btn      = z_pcb_bot - plunger_d/2 + btn_z_off; // button centre: top of the pusher level with the PCB underside

// ------------------------------ parts --------------------------------
module usb_cut() {
    translate([usb_front[0], usb_front[1], z_pcb_bot - usb_zc - usb_win_h/2])
        rotate([0, 0, usb_ang])
            translate([-1.8, -usb_win_w/2, 0])       // starts inside the cavity
                cube([wall + 8, usb_win_w, usb_win_h]);
}

module button_holes() {
    for (a = btn_angles)
        rotate([0, 0, a])
            translate([inner_r - 0.5, 0, z_btn])
                rotate([0, 90, 0]) cylinder(d = btn_hole_d, h = wall + 1);
}

// Outer shape of the base with a softly rounded bottom edge. The curve ends in a
// 45-degree skirt, so it prints upright without supports.
bevel_r     = 8;     // radius of the rounded lower edge
bevel_h     = 3;     // height of the 45-degree skirt under the curve

module base_outer() {
    zc    = bevel_h + bevel_r * sin(45);                 // height where the wall starts to curve
    r_end = outer_r - bevel_r + bevel_r * cos(45);
    rotate_extrude()
        polygon(concat(
            [[0, 0], [r_end - bevel_h, 0]],
            [for (a = [-45 : 3 : 0]) [outer_r - bevel_r + bevel_r * cos(a), zc + bevel_r * sin(a)]],
            [[outer_r, z_wall_top], [0, z_wall_top]]));
}

module base() {
    difference() {
        union() {
            difference() {
                base_outer();
                translate([0, 0, floor_t]) cylinder(r = inner_r, h = z_wall_top);
            }
            for (p = mount_holes)               // PCB standoffs
                translate([p[0], p[1], 0]) cylinder(d = boss_d, h = z_pcb_bot);
        }
        for (p = mount_holes)                   // screw pilot holes, from the top
            translate([p[0], p[1], z_pcb_bot - boss_pilot_h])
                cylinder(d = pilot_d, h = boss_pilot_h + 1);
        translate([0, 0, z_wall_top - lip_h - 0.2])          // groove for the lid lip
            difference() {
                cylinder(r = lip_r_out + lip_gap, h = lip_h + 1);
                translate([0, 0, -1]) cylinder(r = lip_r_in - lip_gap, h = lip_h + 3);
            }
        usb_cut();
        button_holes();
    }
}

module lid() {
    difference() {
        union() {
            difference() {                                   // plate + locating ring with the big opening
                union() {
                    translate([0, 0, z_wall_top]) cylinder(r = outer_r, h = lid_t);
                    translate([0, 0, z_wall_top + lid_t])               // bayonet ring for the tube
                        bay_ring(lid_ring_h);
                    translate([0, 0, z_wall_top - lip_h])               // locating lip
                        difference() {
                            cylinder(r = lip_r_out, h = lip_h + 0.01);
                            translate([0, 0, -1]) cylinder(r = lip_r_in, h = lip_h + 2);
                        }
                }
                translate([0, 0, z_wall_top - 1])
                    cylinder(d = lid_hole_d, h = lid_t + 2);
                for (a = [0, -run_deg])                              // "open" / "lock" notches on the rim
                    rotate([0, 0, a]) translate([outer_r - 0.6, -mark_w / 2, z_wall_top - 0.01])
                        cube([1.2, mark_w, lid_t + 0.02]);
            }
            for (p = mount_holes) {                          // added AFTER the opening is cut
                translate([p[0], p[1], z_pcb_top])           // screw post, rests on the PCB
                    cylinder(d = post_d, h = top_clear + 0.01);
                hull() {                                     // arm tying the post to the lid ring
                    translate([p[0], p[1], z_wall_top])
                        cylinder(d = tab_w, h = lid_t);
                    translate([0, 0, z_wall_top]) translate(p / norm(p) * (outer_r - 4))
                        cylinder(d = tab_w, h = lid_t);
                }
            }
        }
        for (p = mount_holes) translate([p[0], p[1], 0]) {   // screw clearance + head recess
            translate([0, 0, z_pcb_top - 0.01])
                cylinder(d = screw_clear_d, h = top_clear + lid_t + 1);
            translate([0, 0, z_wall_top + lid_t - cbore_h])
                cylinder(d = cbore_d, h = cbore_h + 1);
        }
    }
}

// one pusher, built along +X with its flange face at x = 0 going inward
module plunger() {
    translate([-flange_t, 0, 0]) rotate([0, 90, 0]) cylinder(d = flange_d, h = flange_t);
    rotate([0, 90, 0]) cylinder(d = plunger_d, h = wall + plunger_out);
}

module plungers_in_place() {
    for (a = btn_angles)
        rotate([0, 0, a]) translate([inner_r, 0, z_btn]) plunger();
}

// Translucent stand-in for the PCB and the parts that matter for fit
module pcb_ghost() {
    color("green", 0.45) translate([0, 0, z_pcb_bot]) difference() {
        cylinder(d = pcb_d, h = pcb_t);
        for (p = mount_holes) translate([p[0], p[1], -1]) cylinder(d = 2, h = pcb_t + 2);
    }
    color("silver", 0.8)   // USB-C receptacle, hanging below the board
        translate([usb_front[0], usb_front[1], z_pcb_bot - usb_body_h]) rotate([0, 0, usb_ang])
            translate([-6.5, -usb_body_w/2, 0]) cube([6.5, usb_body_w, usb_body_h]);
    color("blue", 0.5)     // U1 module footprint, assumed 5 mm tall, below the board
        translate([1.58 - 25, -(33.13 - 25), z_pcb_bot - 5]) cube([21.1, 16, 5]);
    color("red", 0.8)      // switch actuators (drawn at button height)
        for (a = btn_angles) rotate([0, 0, a])
            translate([btn_tip_r - 2, -0.9, z_btn - 0.9]) cube([2, 1.8, 1.8]);
}

// ------------------------ light tube + cap ----------------------------
// Tube: same outside diameter as the base. It rests on the lid plate and is
// located by a thin ring on the lid. Print it in translucent / natural /
// white filament (2 perimeters = 0.8 mm wall).
tube_h      = 100;                      // height of the glowing section
tube_wall   = 0.8;                      // thin so light shines through (2 perimeters with a 0.4 mm nozzle)
tube_od     = outer_d;                  // flush with the base
tube_id     = tube_od - 2 * tube_wall;
lid_ring_d  = tube_id - 0.4;                // ring on the lid (0.2 mm clearance each side)
ring_wall   = 3.0;                          // thickness of the lid ring / cap spigot (bayonet slots are cut in it)
lid_ring_h  = 6;                            // ring height above the lid plate

// Bayonet twist-lock: 3 lugs on the INSIDE of each tube end, L-slots in the
// lid ring and in the cap spigot.
lug_n       = 3;                            // number of lugs / slots
lug_w       = 5.0;                          // lug width (tangential)
lug_h       = 2.4;                          // lug height (axial)
lug_depth   = 1.0;                          // how far a lug sticks inward
lug_c       = 2.4;                          // lug centre, measured from the end of the tube
slot_gd     = 1.2;                          // slot depth into the ring wall (lug tip clearance 0.4)
slot_ax     = 0.4;                          // extra slot height over the lug (total)
slot_tan    = 0.8;                          // extra slot width over the lug (total)
run_arc     = 12;                           // twist travel, mm along the ring
bump_h      = 0.4;                          // detent bump height (lug is 0.1-0.3 mm tighter over the bump)
mark_w      = 1.5;                          // alignment notches on the rims

// Cap: rounded top, plugs into the tube with a thin spigot ring.
cap_h       = 16;                       // body height above the tube
cap_fillet  = 8;                        // rounding of the top edge
cap_top_t   = 11;                       // solid thickness under the top surface
spigot_h    = 6;                        // spigot depth inside the tube
spigot_od   = tube_id - 0.4;            // 0.2 mm clearance each side (same as the lid ring)

// Handle: flat bail that folds into a recess in the top of the cap
handle_t    = 8;                        // thickness (thick enough for the pin sockets)
handle_w    = 26;                       // width (along the hinge axis)
handle_l    = 26;                       // length from hinge axis to the far end
handle_arm  = 5.5;                      // frame width around the finger window
handle_gap  = 0.4;                      // clearance around the handle in its recess

// Hinge: TWO short, thick printed pins, one pressed in from each side of the cap.
// Each pin runs through the cap wall and ends in a blind socket in the handle.
pin_d       = 4.0;
pin_head_d  = 7.0;
pin_head_h  = 1.5;
pin_barb_d  = pin_d + 0.5;              // grip barb, squeezes into the cap bore
pin_bore_clear = 0.2;                   // cap bore = pin_d + this
pin_socket_d = 4.5;                     // depth of the blind socket in each end of the handle

cap_r       = tube_od / 2;
hinge_x     = -handle_l / 2;            // hinge axis position on the cap (x)
hinge_z     = cap_h - handle_t / 2;     // hinge axis height (middle of handle thickness)
z_lid_top   = z_wall_top + lid_t;
z_tube_top  = z_lid_top + tube_h;

function arc_deg(s, r) = s / r * 180 / PI;
bay_ro      = lid_ring_d / 2;               // outside radius of lid ring / spigot
bay_rmid    = bay_ro - slot_gd / 2;
run_deg     = arc_deg(run_arc, bay_rmid);   // twist angle
function cap_r_at(z) = z <= cap_h - cap_fillet ? cap_r
    : (cap_r - cap_fillet) + sqrt(max(0, pow(cap_fillet, 2) - pow(z - (cap_h - cap_fillet), 2)));
pin_y_exit  = sqrt(pow(cap_r_at(hinge_z), 2) - pow(hinge_x, 2));   // where the pin hole leaves the cap
pin_y_head  = pin_y_exit - 0.4;                                     // |y| of the outer face of a pin head
pin_y_tip   = handle_w / 2 - pin_socket_d + 0.5;                    // |y| of the pin tip (0.5 mm short of the socket bottom)
pin_len     = pin_y_head - pin_y_tip;

// Bayonet ring (lid ring / cap spigot): plate end at z=0, free edge at z=h.
// L-slots: a vertical entry from the free edge, then a run that turns toward
// -angle (clockwise seen from +Z). The cap spigot uses it mirrored in Z.
module bay_ring(h) {
    z0 = lug_c - (lug_h + slot_ax) / 2;
    z1 = lug_c + (lug_h + slot_ax) / 2;
    aw = arc_deg(lug_w + slot_tan, bay_rmid);
    union() {
        difference() {
            translate([0, 0, -0.01]) difference() {
                cylinder(d = 2 * bay_ro, h = h + 0.01);
                translate([0, 0, -1]) cylinder(d = 2 * bay_ro - 2 * ring_wall, h = h + 3);
            }
            mirror([0, 1, 0]) for (k = [0:lug_n - 1]) rotate([0, 0, k * 360 / lug_n]) {
                rotate([0, 0, -aw / 2]) rotate_extrude(angle = run_deg + aw)       // the twist run
                    translate([bay_ro - slot_gd, z0]) square([slot_gd + 0.5, z1 - z0]);
                rotate([0, 0, -aw / 2]) rotate_extrude(angle = aw)                 // the entry
                    translate([bay_ro - slot_gd, z0]) square([slot_gd + 0.5, h + 1 - z0]);
            }
        }
        // detent bumps on the far wall of each run
        mirror([0, 1, 0]) for (k = [0:lug_n - 1]) rotate([0, 0, k * 360 / lug_n])
            rotate([0, 0, arc_deg(6.5, bay_rmid)]) rotate_extrude(angle = arc_deg(2, bay_rmid))
                translate([bay_ro - slot_gd - 0.01, z1 - bump_h]) square([slot_gd + 0.01, bump_h + 0.01]);
    }
}

module lug() {   // one lug on the tube's inner wall, centred on z = 0, angle 0
    rotate([90, 0, 0]) linear_extrude(height = lug_w, center = true)
        polygon([[tube_id / 2 + 0.3, -lug_h / 2], [tube_id / 2 - lug_depth, -lug_h / 2],
                 [tube_id / 2 - lug_depth,  lug_h / 2], [tube_id / 2 + 0.3,  lug_h / 2]]);
}

module tube() {
    difference() {
        union() {
            difference() {
                cylinder(d = tube_od, h = tube_h);
                translate([0, 0, -1]) cylinder(d = tube_id, h = tube_h + 2);
            }
            for (k = [0:lug_n - 1]) rotate([0, 0, k * 360 / lug_n]) {
                translate([0, 0, lug_c]) lug();                 // lugs for the lid
                translate([0, 0, tube_h - lug_c]) lug();        // lugs for the cap
            }
        }
        for (zz = [0, tube_h - 2])                              // index notch, in line with a lug
            translate([tube_od / 2 - 0.25, -mark_w / 2, zz]) cube([1, mark_w, 2]);   // only 0.25 mm deep
    }
}

module cap_outer() {
    rotate_extrude()
        union() {
            square([cap_r, cap_h - cap_fillet]);
            square([cap_r - cap_fillet, cap_h]);
            translate([cap_r - cap_fillet, cap_h - cap_fillet]) circle(cap_fillet);
        }
}

// cap built with its underside (tube seat) at z = 0 and the spigot below it
module cap() {
    pocket_x0 = hinge_x - (handle_t / 2 + handle_gap);
    pocket_x1 = hinge_x + handle_l + 0.5;
    pocket_z0 = cap_h - handle_t - handle_gap;
    union() {
        difference() {
            cap_outer();
            translate([0, 0, -0.01])                          // hollow underside
                cylinder(d = 2 * bay_ro - 2 * ring_wall, h = cap_h - cap_top_t + 0.01);
            // recess the handle folds into
            translate([pocket_x0, -(handle_w / 2 + handle_gap), pocket_z0])
                cube([pocket_x1 - pocket_x0, handle_w + 2 * handle_gap, cap_h]);
            // thumb notch to get a finger under the folded handle
            translate([pocket_x1, 0, pocket_z0]) cylinder(d = 14, h = cap_h);
            // hinge bore straight through the cap; the two pins go in from either side
            translate([hinge_x, pin_y_exit + 2, hinge_z]) rotate([90, 0, 0])
                cylinder(d = pin_d + pin_bore_clear, h = 2 * (pin_y_exit + 2));
            for (sy = [-1, 1])                                  // recesses so the pin heads sit flush
                translate([hinge_x, sy * (pin_y_head - pin_head_h), hinge_z]) rotate([-sy * 90, 0, 0])
                    cylinder(d = pin_head_d + 0.4, h = 40);
            for (a = [0, -run_deg])                           // "open" / "lock" notches on the rim
                rotate([0, 0, a]) translate([cap_r - 0.6, -mark_w / 2, -0.01])
                    cube([1.2, mark_w, 2]);
        }
        mirror([0, 0, 1]) bay_ring(spigot_h);                 // bayonet spigot (slots cut inside)
    }
}

// printed hinge pin: axis along +Z, head outer face at z = 0, shaft toward +Z
module hinge_pin() {
    cylinder(d = pin_head_d, h = pin_head_h);
    cylinder(d = pin_d, h = pin_len);
    translate([0, 0, pin_len - 7]) cylinder(d = pin_barb_d, h = 0.8);        // grip barb
}

// handle: hinge axis at the origin along Y, plate extends along +X
module handle() {
    r_end = 5;
    difference() {
        union() {
            translate([0, 0, -handle_t / 2]) linear_extrude(handle_t)
                hull() {
                    translate([0, -handle_w / 2]) square([0.01, handle_w]);
                    translate([handle_l - r_end,  handle_w / 2 - r_end]) circle(r_end);
                    translate([handle_l - r_end, -handle_w / 2 + r_end]) circle(r_end);
                }
            rotate([90, 0, 0]) cylinder(d = handle_t, h = handle_w, center = true);   // hinge knuckle
        }
        translate([handle_t / 2 + 3, 0, 0])                    // finger window
            linear_extrude(handle_t + 2, center = true)
                offset(r = 2) offset(delta = -2)
                    translate([0, -(handle_w - 2 * handle_arm) / 2])
                        square([handle_l - handle_t / 2 - 3 - handle_arm, handle_w - 2 * handle_arm]);
        for (sy = [-1, 1])                                      // blind pin sockets in both ends
            translate([0, sy * (handle_w / 2 - pin_socket_d / 2 + 0.5), 0]) rotate([90, 0, 0])
                cylinder(d = pin_d + 0.4, h = pin_socket_d + 1, center = true);
    }
}

module handle_on_cap() {
    translate([hinge_x, 0, hinge_z]) rotate([0, -handle_angle, 0]) handle();
}

// ----------------------------- output --------------------------------
module assembly() {
    difference() {
        union() {
            color("lightgray")  base();
            color("steelblue")  lid();
            color("orange")     plungers_in_place();
            if (show_pcb_ghost) pcb_ghost();
            color("white", 0.55) translate([0, 0, z_lid_top]) rotate([0, 0, -run_deg]) tube();   // twisted to "lock"
            translate([0, 0, z_tube_top]) {
                color("steelblue") cap();
                color("orange") handle_on_cap();
                color("silver") for (sy = [-1, 1])
                    translate([hinge_x, sy * pin_y_head, hinge_z]) rotate([sy * 90, 0, 0]) hinge_pin();
            }
        }
        if (cutaway) translate([0, -100, -1]) cube([100, 100, 300]);  // remove the X>0,Y<0 quarter
    }
}

// pusher standing upright on its flange (print orientation)
module plunger_flat() { translate([0, 0, flange_t]) rotate([0, -90, 0]) plunger(); }

module plunger_row(x0, y0) {
    for (i = [0:len(btn_angles)-1]) translate([x0 + i * (flange_d + 2), y0, 0]) plunger_flat();
}

module lid_flipped() { translate([0, 0, z_wall_top + lid_t + lid_ring_h]) rotate([180, 0, 0]) lid(); }

// cap printed open-side down (spigot on the bed); handle printed flat
module cap_print()    { translate([0, 0, spigot_h]) cap(); }
module handle_print() { translate([0, 0, handle_t / 2]) handle(); }
// both pins, lying along X (head at the left)
module pin_print()    { for (i = [0, 1]) translate([0, i * (pin_head_d + 3), pin_head_d / 2]) rotate([0, 90, 0]) hinge_pin(); }

if (part == "base")          base();
else if (part == "lid")      lid_flipped();
else if (part == "plungers") plunger_row(0, 0);
else if (part == "tube")     tube();
else if (part == "cap")      cap_print();
else if (part == "handle")   handle_print();
else if (part == "pin")      pin_print();
else if (part == "printc1") {          // colour 1: diffuser + buttons
    tube();
    plunger_row(-14, -outer_r - 10);
}
else if (part == "printc2") {          // colour 2: everything else
    base();
    translate([78, 0, 0]) lid_flipped();
    translate([156, 0, 0]) cap_print();
    translate([0, -54, 0]) handle_print();
    translate([40, -82, 0]) pin_print();
}
else if (part == "print") {
    base();
    translate([outer_r * 2 + 6, 0, 0]) lid_flipped();
    plunger_row(-outer_r, -outer_r - 8);
    translate([outer_r * 2 + 6 + 78, 0, 0]) tube();
    translate([outer_r * 2 + 6 + 78 + 78, 0, 0]) cap_print();
    translate([outer_r * 2 + 6 + 78 + 78, -52, 0]) handle_print();
    translate([outer_r * 2 + 6 + 78 + 78 - 12, -82, 0]) pin_print();
}
else assembly();
