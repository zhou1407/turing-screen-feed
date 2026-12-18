#!/bin/sh
set -eu
D=/tmp/turing-screen-stage
echo "=== preinstall guard ==="
for f in /usr/bin/turing-screen /etc/init.d/turing-screen /etc/config/turing-screen /etc/hotplug.d/tty/20-turing-screen; do
  if [ -e "$f" ] || [ -L "$f" ]; then echo "REFUSING: unexpected existing target $f"; exit 4; fi; echo "absent: $f"; done
echo "=== install files ==="
mkdir -p /usr/share/turing-screen/licenses /etc/hotplug.d/tty
cp "$D/turing-screen" /usr/bin/turing-screen
chmod 0755 /usr/bin/turing-screen
cp "$D/turing-screen.init" /etc/init.d/turing-screen
chmod 0755 /etc/init.d/turing-screen
cp "$D/turing-screen.config.configured" /etc/config/turing-screen
chmod 0600 /etc/config/turing-screen
cp "$D/turing-screen.hotplug" /etc/hotplug.d/tty/20-turing-screen
chmod 0755 /etc/hotplug.d/tty/20-turing-screen
cp "$D/licenses/Rajdhani-OFL.txt" /usr/share/turing-screen/licenses/Rajdhani-OFL.txt
cp "$D/licenses/JetBrainsMono-OFL.txt" /usr/share/turing-screen/licenses/JetBrainsMono-OFL.txt
chmod 0644 /usr/share/turing-screen/licenses/*
cp "$D/turing-screen.config.configured" /usr/share/turing-screen/config.installed
chmod 0600 /usr/share/turing-screen/config.installed
echo "=== syntax and uci validation ==="
sh -n /etc/init.d/turing-screen; echo init_syntax_ok
sh -n /etc/hotplug.d/tty/20-turing-screen; echo hotplug_syntax_ok
uci -q show turing-screen
echo "=== enable at boot ==="
/etc/init.d/turing-screen enable
ls -l /etc/rc.d/*turing-screen
echo "=== installed hashes ==="
sha256sum /usr/bin/turing-screen /etc/init.d/turing-screen /etc/config/turing-screen /etc/hotplug.d/tty/20-turing-screen
echo "=== installed sizes ==="
wc -c /usr/bin/turing-screen
echo "=== not started yet ==="
/etc/init.d/turing-screen running; echo running_rc=$?
echo "INSTALL_DONE"