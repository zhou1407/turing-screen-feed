#!/bin/sh
echo "=== cleanup only our staging directory ==="
D=/tmp/turing-screen-stage
if [ -d "$D" ]; then ls -ld "$D"; rm -rf -- "$D"; fi
if [ -e "$D" ]; then echo "STAGING_STILL_EXISTS"; exit 1; else echo "STAGING_REMOVED $D"; fi
echo "=== service left running ==="
/etc/init.d/turing-screen running; echo running_rc=$?
PID=$(pidof turing-screen | tr " " "\n" | head -1); echo "PID=$PID"
ls -l /proc/$PID/fd/3
ubus call service list '{"name":"turing-screen"}' 2>&1 | grep -E "running|pid|respawn_count|incarnation"
cat /etc/config/turing-screen | grep -E "option (enabled|port|iface|temp_source|brightness|interval|show_memory|show_threads|top_n|invert|mirror)"
echo "=== installed file check ==="
sha256sum /usr/bin/turing-screen /etc/init.d/turing-screen /etc/config/turing-screen /etc/hotplug.d/tty/20-turing-screen
logread -e turing-screen | tail -5
df -k /overlay /tmp 2>/dev/null | tail -3