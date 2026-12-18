#!/bin/sh
echo '=== pre-deploy ==='
ls -l /etc/init.d/rpcd /etc/init.d/uhttpd 2>&1
/etc/init.d/turing-screen running; echo init-running-rc=$?
pidof turing-screen
logread | grep ' turing-screen' | tail -n 8
ls -ld /root/ts-v2.0.0-backup /root/ts-v1.0.0-backup 2>&1
ls -l /tmp/turing-screen-refresh.json 2>&1
cat /tmp/turing-screen-refresh.json 2>/dev/null
echo
