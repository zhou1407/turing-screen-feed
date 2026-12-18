#!/bin/sh
pid=$(pidof turing-screen | awk '{print $1}')
echo pid=$pid
ls -l /proc/$pid/fd 2>&1
for f in /proc/$pid/fd/*; do echo fd=$f target=$(readlink $f 2>&1); done
echo readlink_all; readlink /proc/$pid/fd/* 2>&1
echo ubus_pid; ubus call service list '{"name":"turing-screen"}' 2>/dev/null | jsonfilter -e '@["turing-screen"].instances.*.pid' 2>&1
readlink /proc/$pid/fd/* 2>/dev/null | sed -n 's#^/dev/\(tty[A-Za-z0-9]*\)$#\1#p'
