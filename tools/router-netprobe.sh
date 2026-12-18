#!/bin/sh
echo "=== default routes ==="; ip -4 route show default 2>&1 || cat /proc/net/route
echo "=== uci network identities ==="
uci show network 2>/dev/null | grep -E '=interface|network\.[^.]+\.type=|network\.[^.]+\.proto=|network\.[^.]+\.ifname=|network\.[^.]+\.device=|network\.[^.]+\.ports=' | sed -E "s/(password|key|secret|passwd)=.*/\1=(redacted)/"
echo "=== ip -o link ==="; ip -o link show 2>&1 | cut -c1-240
echo "=== wireless uci identities ==="; uci show wireless 2>/dev/null | grep -E "=wifi-iface|wireless\.[^.]+\.device=|network=" | cut -c1-200
echo "=== cpu count ==="; grep -c "^processor" /proc/cpuinfo; grep -m4 -E "^(model name|Hardware|Processor|CPU part)" /proc/cpuinfo
echo "=== panel tty attributes before ==="; stty -a -F /dev/ttyACM0 2>&1 | head -2 || true
echo "=== disk for logs ==="; df -k /tmp /overlay | tail -2