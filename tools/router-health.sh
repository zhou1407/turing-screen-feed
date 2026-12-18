#!/bin/sh
PID=$(pidof turing-screen | tr " " "\n" | head -1)
echo "PID=$PID"
echo "=== service state ==="
/etc/init.d/turing-screen running; echo running_rc=$?
echo "=== process and serial fd ==="
ls -l /proc/$PID/exe /proc/$PID/fd 2>&1 | head -20
echo "=== status snapshot 1 ==="
grep -E "^(Name|State|VmRSS|VmSize|Threads|voluntary_ctxt_switches|nonvoluntary_ctxt_switches)" /proc/$PID/status
echo "io1: $(tr "\n" " " < /proc/$PID/io)"
echo "stat1: $(cat /proc/$PID/stat)"
echo "=== live sample (dry, does not open panel) ==="
/usr/bin/turing-screen --once --json --interval 1.0 --iface br-lan --temp-source hwmon0/temp1_input --top 5 --show-memory 1 --show-threads 1 > /tmp/turing-screen-stage/live-sample.json 2> /tmp/turing-screen-stage/live-sample.err; echo sample_rc=$?
cat /tmp/turing-screen-stage/live-sample.json
echo "=== observe for 5 seconds ==="
sleep 5
/etc/init.d/turing-screen running; echo running_after_5s_rc=$?
PID2=$(pidof turing-screen | tr " " "\n" | head -1); echo "PID_AFTER=$PID2"
echo "io2: $(tr "\n" " " < /proc/$PID2/io)"
echo "stat2: $(cat /proc/$PID2/stat)"
echo "=== status snapshot 2 ==="
grep -E "^(Name|State|VmRSS|VmSize|Threads|voluntary_ctxt_switches|nonvoluntary_ctxt_switches)" /proc/$PID2/status
echo "=== procd respawn state ==="
ubus call service list '{"name":"turing-screen"}' 2>&1 | grep -E "running|pid|respawn_count|incarnation"
echo "=== turing logs ==="
logread -e turing-screen | tail -12
echo "=== usb/usb serial errors recent ==="
dmesg | grep -Ei "ttyACM|cdc_acm|5-1|usb.*error" | tail -8
echo "=== done ==="