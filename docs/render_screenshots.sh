#!/bin/bash
# Renders every screenshot used in Report.md into docs/screenshots/.
# Run from the project folder after building:  bash docs/render_screenshots.sh [path/to/CafeScene]
# Without a display (server, container) it uses xvfb-run if available.
set -e
BIN=${1:-build/CafeScene}
OUT=docs/screenshots
mkdir -p "$OUT"
RUN=""
if [ -z "$DISPLAY" ] && command -v xvfb-run >/dev/null; then RUN="xvfb-run -a -s '-screen 0 1280x720x24'"; fi
shot() { eval "$RUN" "$BIN" --screenshot "$OUT/$1.png" "${@:2}"; }

TABLES="--pos 0.6,1.7,0.6 --yaw -105 --pitch -18"
WINDOW="--pos 4.5,1.65,-2.0 --yaw -124 --pitch -6"
DOOR="--pos 1.2,1.6,0.6 --yaw 165 --pitch -6"
shot 01_overview_day
shot 02_overview_night --night
shot 03_window_sunlight $WINDOW
shot 04_mirror --pos -2.5,1.6,1.5 --yaw -55 --pitch -4
shot 05_mirror_other_view --pos -1.8,1.6,-4.0 --yaw -128 --pitch -4
shot 06_door_closed $DOOR
shot 07_door_open --door-open $DOOR
shot 08_glass_counter --pos 1.6,1.55,-1.6 --yaw -10 --pitch -22 --fov 55
shot 09_night_tables --night $TABLES
shot 10a_point_dim --night --spots-off --point-intensity 0.5 $TABLES
shot 10b_point_bright --night --spots-off --point-intensity 4.0 $TABLES
shot 11a_point_left --night --spots-off --point-pos -2.6,2.4,1.2 $TABLES
shot 11b_point_right --night --spots-off --point-pos 3.0,2.4,-1.0 $TABLES
shot 12a_sun_high --sun-angles -25,60 $WINDOW
shot 12b_sun_low --sun-angles 15,14 $WINDOW
shot 13a_only_sun --point-off --spots-off $TABLES
shot 13b_only_point --night --sun-off --spots-off $TABLES
shot 13c_only_spots --night --sun-off --point-off $TABLES
shot 14a_shadows_on --night --spots-off $TABLES
shot 14b_shadows_off --night --spots-off --no-shadows $TABLES
shot 15_open_door_night --night --door-open $DOOR
