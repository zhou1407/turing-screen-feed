#!/bin/sh
echo before
/usr/libexec/turing-screen-ctl status
for x in /sys/class/tty/ttyACM0/device /sys/class/tty/ttyACM0/device/driver; do readlink -f $x; done
ls /sys/bus/usb/drivers/cdc_acm | head
ls -l /etc/hotplug.d/tty/20-turing-screen /etc/hotplug.d/usb/20-turing-screen
ls /dev/ttyACM* 2>/dev/null
cat /proc/uptime
