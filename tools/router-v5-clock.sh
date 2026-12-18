#!/bin/sh
echo "date_ns: $(date +%s%N 2>&1)"
echo "uptime: $(cat /proc/uptime)"
echo "timer: $(awk 'BEGIN{print srand()}' 2>&1)"
echo "which: $(command -v awk) $(command -v base64) $(command -v cmp) $(command -v timeout)"