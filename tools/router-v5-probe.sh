#!/bin/sh
echo "=== release ==="; cat /etc/openwrt_release 2>/dev/null; uname -m
echo "=== service ==="; /etc/init.d/turing-screen running; echo rc=$?; pgrep -af turing-screen 2>/dev/null || pgrep turing-screen
echo "=== versions ==="; ls -ld /www/luci-static/resources /usr/share/luci/menu.d /usr/share/rpcd/acl.d /usr/lib/lua/luci /usr/libexec/rpcd 2>&1 | head -20
cat /etc/uci-defaults/* 2>/dev/null | grep -i luci | head -3
echo "=== installed pkgs ==="; (apk list --installed 2>/dev/null || apk info 2>/dev/null) | grep -E "^(luci|rpcd|uhttpd|ubus|jsonfilter)" | head -80
echo "=== menu.des ==="; for f in /usr/share/luci/menu.d/*.json; do basename "$f"; done | head -40
echo "=== view files ==="; find /www/luci-static/resources/view -maxdepth 2 -type f 2>/dev/null | head -25
echo "=== rpcd list ==="; ubus -S list 2>/dev/null | grep -E "^(luci|session|uci|service|rpc|file)" | head -30
echo "=== uhttpd ==="; ps w 2>/dev/null | grep -E "uhttpd|nginx|httpd" | grep -v grep | cut -c1-200 | head -10
echo "=== existing menu sample ==="; head -c 1400 /usr/share/luci/menu.d/luci-mod-system.json 2>/dev/null; echo
echo "=== luci acl sample ==="; ls /usr/share/rpcd/acl.d | head -20
echo "=== root ==="; ls -l /www/cgi-bin/ /usr/share/ucitrack/ 2>/dev/null | head -20