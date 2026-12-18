#!/bin/sh
/etc/init.d/turing-screen restart; echo restart_rc=$?
sleep 2
pid=$(pidof turing-screen | awk '{print $1}'); echo pid=$pid exe=$(readlink /proc/$pid/exe)
ls -l /proc/$pid/fd | cat
/etc/init.d/turing-screen running; echo running_rc=$?
/usr/libexec/turing-screen-ctl status
logread | grep turing-screen | tail -8
