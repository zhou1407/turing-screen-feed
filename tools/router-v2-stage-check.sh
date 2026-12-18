#!/bin/sh
D=/tmp/ts-v2-stage
sha256sum $D/turing-screen $D/turing-screen-ctl $D/turing-screen-control.js
for f in turing-screen-ctl turing-screen.init turing-screen.hotplug; do sh -n "$D/$f"; echo "sh-syntax $f rc=$?"; done
echo version: "$($D/turing-screen --version)"
echo '=== list-disks ==='
$D/turing-screen --list-disks
echo '=== list-temps ==='
$D/turing-screen --list-temps | tail -n 6
echo '=== dry-run v2 with real data ==='
time $D/turing-screen --once --json --interval 0.3 --iface br-lan --temp-source hwmon0/temp1_input,hwmon1/temp1_input,hwmon3/temp1_input,hwmon4/temp1_input --disk auto --preview $D/preview.png >$D/dry.json 2>$D/dry.err
echo dry-run-rc=$?
cat $D/dry.json
echo '--- stderr ---'
cat $D/dry.err
echo '--- preview ---'
ls -l $D/preview.png
