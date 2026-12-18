#!/bin/sh
sleep 3
pid=$(pidof turing-screen | awk '{print $1}'); echo pid=$pid exe=$(readlink /proc/$pid/exe 2>&1)
ls -l /proc/$pid/fd 2>&1 | cat
/usr/libexec/turing-screen-ctl status
logread | grep turing-screen | tail -4
head -12 /proc/$pid/status | cat
uptime
