#!/bin/sh
set -e
D=/tmp/ts-v2-stage
BK=/root/ts-v2.0.0-backup
[ ! -e "$BK" ] || { echo 'backup path already exists; refusing to overwrite'; exit 1; }
mkdir -p "$BK"
for f in /usr/bin/turing-screen /etc/config/turing-screen /etc/init.d/turing-screen /etc/hotplug.d/tty/20-turing-screen /usr/libexec/turing-screen-ctl /usr/share/rpcd/acl.d/luci-app-turing-screen.json /usr/share/luci/menu.d/luci-app-turing-screen.json /www/luci-static/resources/view/turing-screen/control.js; do
  cp -p "$f" "$BK/$(basename $f)"
done
echo '=== backup hashes (v1.2 state) ==='
sha256sum /usr/bin/turing-screen /etc/config/turing-screen /usr/libexec/turing-screen-ctl /www/luci-static/resources/view/turing-screen/control.js > "$BK/SHA256SUMS.preinstalled"
cat "$BK/SHA256SUMS.preinstalled"
echo '=== stopping old daemon for this upgrade ==='
/etc/init.d/turing-screen stop || true
sleep 2
pidof turing-screen && echo 'WARNING PID still present' || true
echo '=== install v2 files atomically ==='
atom() { src="$1"; dst="$2"; mode="$3"; cp "$src" "$dst.new"; chmod "$mode" "$dst.new"; mv "$dst.new" "$dst"; }
atom "$D/turing-screen" /usr/bin/turing-screen 755
atom "$D/turing-screen-ctl" /usr/libexec/turing-screen-ctl 755
atom "$D/turing-screen.init" /etc/init.d/turing-screen 755
atom "$D/turing-screen.hotplug" /etc/hotplug.d/tty/20-turing-screen 755
atom "$D/turing-screen.hotplug" /etc/hotplug.d/usb/20-turing-screen 755
atom "$D/turing-screen-control.js" /www/luci-static/resources/view/turing-screen/control.js 644
atom "$D/luci-app-turing-screen.menu.json" /usr/share/luci/menu.d/luci-app-turing-screen.json 644
atom "$D/luci-app-turing-screen.acl.json" /usr/share/rpcd/acl.d/luci-app-turing-screen.json 644
echo '=== migrate existing UCI: remove thread keys, add disk ==='
sed -e '/^[[:space:]]*option show_threads /d' -e '/^[[:space:]]*option top_n /d' /etc/config/turing-screen > /tmp/turing-screen.v2.config
if ! grep -q '^[[:space:]]*option show_disk ' /tmp/turing-screen.v2.config; then printf "\toption show_disk '1'\n\toption disk 'auto'\n" >> /tmp/turing-screen.v2.config; fi
cp /tmp/turing-screen.v2.config /etc/config/turing-screen.new; chmod 644 /etc/config/turing-screen.new; mv /etc/config/turing-screen.new /etc/config/turing-screen
echo '=== start gated v2 service ==='
/etc/init.d/turing-screen start
echo start-rc=$?
sleep 4
/etc/init.d/rpcd reload || true
echo '=== state after deploy ==='
/etc/init.d/turing-screen running; echo init-running-rc=$?
pidof turing-screen
echo '=== installed hashes ==='
sha256sum /usr/bin/turing-screen /usr/libexec/turing-screen-ctl /etc/init.d/turing-screen /etc/config/turing-screen /www/luci-static/resources/view/turing-screen/control.js /usr/share/rpcd/acl.d/luci-app-turing-screen.json /etc/hotplug.d/usb/20-turing-screen
echo '=== uci ==='
uci show turing-screen
echo '=== version ==='
/usr/bin/turing-screen --version
echo '=== status ==='
/usr/libexec/turing-screen-ctl status
echo
echo '=== recent logs ==='
logread | grep ' turing-screen' | tail -n 5
echo '=== refresh stats ==='
cat /tmp/turing-screen-refresh.json
echo
echo DEPLOY-DONE
