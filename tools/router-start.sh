#!/bin/sh
echo "=== installed ==="
ls -l /usr/bin/turing-screen /etc/init.d/turing-screen /etc/config/turing-screen /etc/hotplug.d/tty/20-turing-screen
/etc/init.d/turing-screen enabled; echo enabled_rc=$?
/etc/init.d/turing-screen running; echo running_before_rc=$?
echo "=== start ==="
/etc/init.d/turing-screen start; echo start_rc=$?
sleep 4
/etc/init.d/turing-screen running; echo running_after_rc=$?
echo "=== procd service status ==="
ubus call service list '{"name":"turing-screen"}' 2>&1 | head -c 3500
echo
echo "=== processes ==="
ps w 2>/dev/null | grep -E "turing-screen|/usr/bin/turing" | grep -v grep
for p in /proc/[0-9]*; do c=$(cat "$p/comm" 2>/dev/null || true); [ "$c" = "turing-screen" ] || continue; echo "PID ${p#/proc/} comm=$c"; grep -E "^(VmRSS|VmSize|voluntary_ctxt_switches|State)" "$p/status" 2>/dev/null; echo "cmdline: $(tr "\000" " " < "$p/cmdline")"; done
echo "=== logread turing-screen ==="
logread -e turing-screen 2>&1 | tail -25
echo "=== recent syslog tail ==="
logread 2>/dev/null | tail -12
echo "=== done ==="