#!/bin/sh
echo '=== config after UI apply ==='
cat /etc/config/turing-screen
echo '=== runtime ==='
pid=$(pidof turing-screen | awk '{print $1}'); echo pid=$pid
/usr/libexec/turing-screen-ctl status
ls -l /proc/$pid/fd | cat
echo '=== recent logs ==='
logread | grep 'turing-screen\[' | tail -12
echo '=== hashes ==='
sha256sum /usr/bin/turing-screen /etc/config/turing-screen
echo '=== timers/cpu sanity ==='
cat /proc/$pid/stat | cut -d' ' -f14-17
cat /proc/$pid/status | grep -E 'VmRSS|Threads'
