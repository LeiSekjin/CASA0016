// Moon relief lid, 127.3 mm long edge, with four USB-side grip ridges.
// Original top.scad and top_sleep_moon_relief.scad remain unchanged.
// Units: mm. Printed decorated face upward.
$fn=80;
W=120; D=134; H=56; wall=6.0;
lid_t=3.2; lid_clear=0.35; lid_track_depth=2.5;
lid_z=H-lid_t-lid_clear;
lid_y0=wall-lid_track_depth+lid_clear;
lid_long=127.3;
lid_y1=lid_y0+lid_long;
lid_x1=W-wall-lid_clear;
relief_h=1.2;
cx=lid_x1/2;

union() {
  // Flat cover plate; the two underside stiffening ribs are omitted.
  translate([0,lid_y0,0]) cube([lid_x1,lid_long,lid_t]);

  // Four raised grip ridges near the USB-side sliding entry (x=0).
  for (x=[6,9.5,13,16.5])
    translate([x,54,lid_t]) cube([1.2,24,0.8]);

  // Raised crescent moon.
  translate([cx,85,lid_t]) linear_extrude(height=relief_h)
    difference() {
      circle(r=17);
      translate([8,4]) circle(r=16);
    }

  // Small stars around the moon.
  for (p=[[28,100],[85,102],[34,68],[79,69]])
    translate([p[0],p[1],lid_t]) linear_extrude(height=relief_h)
      polygon(points=[[0,3],[0.8,0.8],[3,0],[0.8,-0.8],[0,-3],[-0.8,-0.8],[-3,0],[-0.8,0.8]]);
}
