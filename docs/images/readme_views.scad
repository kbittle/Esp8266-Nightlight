// README render views for the enclosure. Does not change the model.
// Run docs/images/render.sh: it builds enclosure_lib.scad (the model without its
// part dispatch, per enclosure/DESIGN.md section 6) and puts it on OPENSCADPATH.
include <enclosure_lib.scad>
view = "exterior";      // exterior | cutaway | pcb
lift = 0.05;            // avoids coincident-face speckle in preview

module tube_placed()  { translate([0, 0, z_lid_top + lift]) rotate([0, 0, -run_deg]) tube(); }
module top_placed() {
    translate([0, 0, z_tube_top + 2 * lift]) {
        color("steelblue") cap();
        color("orange") handle_on_cap();
        color("silver") for (sy = [-1, 1])
            translate([hinge_x, sy * pin_y_head, hinge_z]) rotate([sy * 90, 0, 0]) hinge_pin();
    }
}
module quarter_cut() { translate([0, -100, -1]) cube([100, 100, 300]); }

if (view == "exterior") {
    color("lightgray") base();
    color("steelblue") lid();
    color("orange") plungers_in_place();
    pcb_ghost();
    color("white", 0.6) tube_placed();
    top_placed();
} else if (view == "cutaway") {
    difference() { color("lightgray") base();  quarter_cut(); }
    difference() { color("steelblue") lid();   quarter_cut(); }
    difference() { color("orange") plungers_in_place(); quarter_cut(); }
    pcb_ghost();
    difference() { color("white", 0.6) tube_placed(); quarter_cut(); }
    difference() { top_placed(); quarter_cut(); }
} else if (view == "pcb") {   // lid, tube and cap removed
    color("lightgray") base();
    color("orange") plungers_in_place();
    pcb_ghost();
}
