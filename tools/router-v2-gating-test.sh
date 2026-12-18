#!/bin/sh
echo '=== unbind (absent) ==='; echo '5-1:1.0' > /sys/bus/usb/drivers/cdc_acm/unbind; echo rc=$?; sleep 2
if /etc/init.d/turing-screen running; then echo unexpected_running=1; else echo running=0; fi; if pidof turing-screen >/dev/null; then echo pidof=$(pidof turing-screen); else echo pidof=none; fi
echo '=== invoke init start while USB absent ==='; /etc/init.d/turing-screen start; echo init_start_rc=$?; sleep 1; if pidof turing-screen >/dev/null; then echo unexpected_pidof=$(pidof turing-screen); else echo pidof_still_none=1; fi; if /etc/init.d/turing-screen running; then echo running_still1=1; else echo running_still0=1; fi; /usr/libexec/turing-screen-ctl status
echo '=== bind back ==='; echo '5-1:1.0' > /sys/bus/usb/drivers/cdc_acm/bind; sleep 3; echo pidof=$(pidof turing-screen); /usr/libexec/turing-screen-ctl status
echo '=== logs ==='; logread | grep -E 'turing-screen' | tail -n 12
