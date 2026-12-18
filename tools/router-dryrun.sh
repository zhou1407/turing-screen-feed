#!/bin/sh
B=/tmp/turing-screen-stage/turing-screen
P=/tmp/turing-screen-stage
START=$(date +%s)
"$B" --once --json --interval 1.0 --iface br-lan --temp-source hwmon0/temp1_input --top 5 --show-memory 1 --show-threads 1 --brightness 80 --invert 0 --mirror 0 --preview "$P/router-preview.png" > "$P/router-preview.json" 2> "$P/router-preview.err"
RC=$?; END=$(date +%s)
echo "RC=$RC ELAPSED_S=$((END-START))"
echo "=== JSON ==="; cat "$P/router-preview.json"
echo "=== STDERR ==="; cat "$P/router-preview.err"
echo "=== PNG ==="; wc -c "$P/router-preview.png"