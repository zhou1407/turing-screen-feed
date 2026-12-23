#!/bin/sh
pid=$(/usr/libexec/turing-screen-ctl status)
echo "$pid"
echo '--- uci ---'
uci show turing-screen
echo '--- proc ---'
p=$(pidof turing-screen); echo pid=$p
if [ -n "$p" ]; then grep -E 'VmRSS|Threads' /proc/$p/status; readlink /proc/$p/fd/3; fi
echo '--- stats ---'
cat /tmp/turing-screen-refresh.json 2>/dev/null; echo
echo '--- last logs ---'
logread | grep ' turing-screen' | tail -n 4
