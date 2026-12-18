#!/bin/sh
B=/tmp/ts-v12-stage/turing-screen
$B --version 2>/dev/null
echo '=== temps ==='; $B --list-temps 2>/dev/null | head -30
echo '=== ifaces ==='; $B --list-ifaces 2>/dev/null | head -20
echo '=== dry-run four temperatures ==='
$B --once --json --interval 0.5 --iface br-lan --temp-source hwmon0/temp1_input,hwmon1/temp1_input,hwmon3/temp1_input,hwmon4/temp1_input --top 5 --preview /tmp/ts-v12-stage/preview4.png > /tmp/ts-v12-stage/preview4.json 2>/tmp/ts-v12-stage/preview4.err
echo rc=$?; cat /tmp/ts-v12-stage/preview4.err; cat /tmp/ts-v12-stage/preview4.json
echo '=== dry-run two temperatures ==='
$B --once --json --interval 0.5 --iface br-lan --temp-source hwmon0/temp1_input,hwmon4/temp1_input --top 5 --preview /tmp/ts-v12-stage/preview2.png > /tmp/ts-v12-stage/preview2.json 2>/tmp/ts-v12-stage/preview2.err
echo rc=$?; cat /tmp/ts-v12-stage/preview2.err; cat /tmp/ts-v12-stage/preview2.json
sha256sum /tmp/ts-v12-stage/preview4.png /tmp/ts-v12-stage/preview2.png
