#!/bin/sh
cat /etc/init.d/rpcd
echo ===
ls -ld /etc/hotplug.d /etc/hotplug.d/usb /www/luci-static/resources/view/turing-screen /usr/share/rpcd/acl.d /usr/share/luci/menu.d
echo ===
uci show turing-screen
echo
