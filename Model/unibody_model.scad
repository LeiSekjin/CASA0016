// 独立打印文件：一体机身；后壁为 12 个 6 x 4 mm 贯穿通风口。
$fn=64;
W=120; D=134; H=56; wall=6.0; floor_t=3.2; fit=0.30;
lid_t=3.2; lid_clear=0.35; lid_track_depth=2.5;
lid_z=H-lid_t-lid_clear; lid_y0=wall-lid_track_depth+lid_clear;
lid_y1=D-wall+lid_track_depth-lid_clear; lid_x1=W-wall-lid_clear;
lid_track_x_end=W-wall;
scd_w=35.8; scd_h=23.8; scd_cx=60; scd_cz=35.5;
mic_d=10.2; mic_cx=60; mic_cz=14.0;
lcd_w=72.5; lcd_h=28.2; lcd_cy=80; lcd_cz=33.7;
button_d=13.7; button_cy=22; button_cz=33.7;
bb_x=21; bb_y=15.5; bb_w=81; bb_d=53; bb_h=9;
wifi_x=7; wifi_y=71; wifi_w=61.2; wifi_d=24.9; wifi_h=18.5;
foam_w=72.3; foam_d=53.1; foam_fit=0.4; bed_top=floor_t+2.4;
// Imports the integrated body geometry; both cover tracks stop before the display-side wall.
use <enclosure.scad>;
body();
