#!/bin/bash
# shots.sh <hour> <waypoint>... : pictures of the same places without and with the plugin. Uses the self-test of gothic-union-fastsave
cd "$(dirname "$0")/.."; S="C:/Program Files (x86)/Steam/steamapps/common/TheChroniclesOfMyrtana/System"; W="$SHOTS"
hour=$1; shift; { echo "load ${SLOT:-17}"; echo "wait ${FIRST:-420}"; for p in "$@"; do echo "beam $p"; echo "wait 420"; done; echo quit; } > "$W/vis.txt"
tasklist | grep -qi gothic2 && { echo "the game is running"; exit 1; }
cp build/zVisuals.dll "$S/Autorun/"; rm -f "$W"/shots/*.png
ROOT="$S/.."; rm -f "$S"/zVisuals-*.bmp "$ROOT"/zVisuals-*.bmp
export ZVISUALS_TEST=$hour; powershell -NoProfile -ExecutionPolicy Bypass -File ../gothic-union-fastsave/tools/selftest.ps1 -Script "$W/vis.txt" -Name visuals -TimeoutSec 100
rm -f "$S/Autorun/zVisuals.dll"; cat "$S/zVisuals.log"; grep -aE 'CRASH|!!!' ../gothic-union-fastsave/results/visuals/log.txt | grep -v LOADBIN
mkdir -p "$W/vis"; rm -f "$W"/vis/*; mv "$S"/zVisuals-*.bmp "$ROOT"/zVisuals-*.bmp "$W/vis/" 2>/dev/null; ls "$W/vis" | wc -l
