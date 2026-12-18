#!/bin/sh
echo '=== stop managed service for instrumented run ==='; /etc/init.d/turing-screen stop; sleep 1; if pidof turing-screen >/dev/null; then echo still_running=$(pidof turing-screen); exit 1; fi
cat /proc/uptime
TS_TRACE_FRAMES=1 TS_STATS_FILE=/tmp/ts-v2-live-stats.json /usr/bin/turing-screen -c /etc/config/turing-screen 2>/tmp/ts-v2-live-trace.log & mp=$!; echo manual_pid=$mp
sleep 8
if kill -0 $mp 2>/dev/null; then echo alive_after_8s=1; else echo alive_after_8s=0; fi
cp /tmp/ts-v2-live-stats.json /tmp/ts-v2-live-stats-copy.json; cat /tmp/ts-v2-live-stats-copy.json
kill -TERM $mp; sleep 1; wait $mp; echo manual_exit=$?
echo '=== trace ==='; cat /tmp/ts-v2-live-trace.log
echo '=== restore managed service ==='; /etc/init.d/turing-screen start; sleep 3; echo pid=$(pidof turing-screen); /usr/libexec/turing-screen-ctl status
