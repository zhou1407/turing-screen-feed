#!/bin/sh
echo '=== precheck ==='; /usr/libexec/turing-screen-ctl status; ls /dev/ttyACM* 2>/dev/null; cat /proc/uptime
echo '=== unbind cdc_acm 5-1:1.0 ==='; echo '5-1:1.0' > /sys/bus/usb/drivers/cdc_acm/unbind; echo unbind_rc=$?
sleep 2
echo '=== after unbind (screen absent) ==='; cat /proc/uptime; ls /dev/ttyACM* 2>/dev/null || echo 'no ttyACM node'; if /etc/init.d/turing-screen running; then echo init_running=1; else echo init_running=0; fi; if pidof turing-screen >/dev/null; then echo pidof=$(pidof turing-screen); else echo pidof=none; fi; /usr/libexec/turing-screen-ctl status
echo '=== bind cdc_acm 5-1:1.0 ==='; echo '5-1:1.0' > /sys/bus/usb/drivers/cdc_acm/bind; echo bind_rc=$?
sleep 3
echo '=== after bind (screen present) ==='; cat /proc/uptime; ls /dev/ttyACM* 2>/dev/null; if /etc/init.d/turing-screen running; then echo init_running=1; else echo init_running=0; fi; echo pidof=$(pidof turing-screen); /usr/libexec/turing-screen-ctl status
echo '=== recent logs ==='; logread | grep -E 'turing-screen|ttyACM|cdc_acm' | tail -n 18
