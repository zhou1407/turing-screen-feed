#!/bin/sh
echo "=== identity ==="; id; uname -a
echo "=== os-release ==="; cat /etc/os-release 2>/dev/null
echo "=== openwrt release ==="; cat /etc/openwrt_release 2>/dev/null; cat /etc/immortalwrt_release 2>/dev/null
echo "=== tools ==="; for x in opkg apk uci procd ubus lsusb stty od tty; do printf "%s: " "$x"; command -v "$x" || echo missing; done
echo "=== memory ==="; head -5 /proc/meminfo
echo "=== usb devices ==="
for d in /sys/bus/usb/devices/*; do
  [ -f "$d/idVendor" ] || continue
  printf "%s vid=" "$(basename "$d")"; cat "$d/idVendor" | tr -d "\n"; printf " pid="; cat "$d/idProduct" | tr -d "\n";
  printf " product="; cat "$d/product" 2>/dev/null | tr -d "\n"; printf " manuf="; cat "$d/manufacturer" 2>/dev/null | tr -d "\n"
  printf " driver="; basename "$(readlink "$d/driver" 2>/dev/null)" 2>/dev/null; echo
done
echo "=== tty candidates ==="
ls -ld /dev/ttyACM* /dev/ttyUSB* 2>&1
for d in /sys/class/tty/ttyACM* /sys/class/tty/ttyUSB*; do [ -e "$d" ] || continue; echo "node $(basename "$d")"; echo " device -> $(readlink -f "$d/device" 2>/dev/null)"; for f in "$d/device/../idVendor" "$d/device/../../idVendor" "$d/device/../product"; do [ -f "$f" ] && printf " %s: %s\n" "$f" "$(cat "$f")"; done; echo " driver: $(basename "$(readlink "$d/device/driver" 2>/dev/null)" 2>/dev/null)"; done
echo "=== acm/usb modules ==="; cat /proc/modules | grep -Ei "cdc_acm|usbserial|usb_storage|dwc3|xhci" | cut -d" " -f1,3
echo "=== dmesg usb tail ==="; dmesg 2>/dev/null | grep -Ei "usb|cdc_acm|ttyACM|turing|1a86|5722" | tail -30
echo "=== existing turing install ==="; ls -l /usr/bin/turing-screen /etc/init.d/turing-screen /etc/config/turing-screen /etc/hotplug.d/tty/20-turing-screen 2>&1; echo "running_rc=$?"; [ -x /etc/init.d/turing-screen ] && /etc/init.d/turing-screen running 2>&1; echo "service_running_rc=$?"
echo "=== processes ==="; ps w 2>/dev/null | grep -Ei "turing|usbmonitor|screen" | grep -v grep
echo "=== storage ==="; df -h / /tmp /overlay /mnt 2>/dev/null
echo "=== lsusb ==="; lsusb 2>/dev/null || echo lsusb-unavailable
echo "=== network interfaces ==="; ls /sys/class/net
echo "=== hwmon/thermal ==="; ls /sys/class/hwmon /sys/class/thermal 2>/dev/null
echo "=== DONE ==="