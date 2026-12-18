#!/bin/sh
set -e
D=/tmp/ts-v12-stage; B=/root/ts-v1.0.0-backup
mkdir -p "$B"
cp -p /usr/bin/turing-screen "$B/turing-screen"
cp -p /etc/config/turing-screen "$B/turing-screen.config"
cp -p /etc/init.d/turing-screen "$B/turing-screen.init"
cp -p /etc/hotplug.d/tty/20-turing-screen "$B/turing-screen.hotplug"
sha256sum "$B/turing-screen" "$B/turing-screen.config"
install_atomic() { src="$1"; dst="$2"; mode="$3"; cp "$src" "$dst.new"; chmod "$mode" "$dst.new"; mv "$dst.new" "$dst"; }
install_atomic "$D/turing-screen" /usr/bin/turing-screen 755
install_atomic "$D/turing-screen-ctl" /usr/libexec/turing-screen-ctl 755
cp "$D/turing-screen.init" /etc/init.d/turing-screen.new; chmod 755 /etc/init.d/turing-screen.new; mv /etc/init.d/turing-screen.new /etc/init.d/turing-screen
install_atomic "$D/turing-screen.hotplug" /etc/hotplug.d/tty/20-turing-screen 644
install_atomic "$D/menu.json" /usr/share/luci/menu.d/luci-app-turing-screen.json 644
install_atomic "$D/acl.json" /usr/share/rpcd/acl.d/luci-app-turing-screen.json 644
mkdir -p /www/luci-static/resources/view/turing-screen
install_atomic "$D/turing-screen-control.js" /www/luci-static/resources/view/turing-screen/control.js 644
mkdir -p /usr/share/turing-screen/licenses
cp "$D/licenses/Rajdhani-OFL.txt" "$D/licenses/JetBrainsMono-OFL.txt" /usr/share/turing-screen/licenses/
install_atomic "$D/turing-screen.config.h69k" /etc/config/turing-screen 644
echo '=== installed files ==='
ls -l /usr/bin/turing-screen /usr/libexec/turing-screen-ctl /etc/init.d/turing-screen /etc/config/turing-screen /usr/share/luci/menu.d/luci-app-turing-screen.json /usr/share/rpcd/acl.d/luci-app-turing-screen.json /www/luci-static/resources/view/turing-screen/control.js
echo '=== versions/hashes ==='
/usr/bin/turing-screen --version 2>/dev/null
sha256sum /usr/bin/turing-screen /usr/libexec/turing-screen-ctl /www/luci-static/resources/view/turing-screen/control.js /etc/config/turing-screen
echo '=== helper after install ==='
/usr/libexec/turing-screen-ctl status
echo '=== service state (old process still until restart) ==='
pidof turing-screen; /etc/init.d/turing-screen running; echo rc=$?
ls -l /etc/rc.d/*turing* 2>/dev/null | cat
