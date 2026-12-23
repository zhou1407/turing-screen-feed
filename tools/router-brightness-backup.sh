#!/bin/sh
set -eu
B=/root/ts-brightness-v4.1.1-backup
[ ! -e "$B" ] || { echo 'backup exists'; exit 1; }
mkdir -p "$B"
cp -p /usr/bin/turing-screen "$B/turing-screen"
cp -p /etc/config/turing-screen "$B/turing-screen.config"
cp -p /www/luci-static/resources/view/turing-screen/control.js "$B/turing-screen-control.js"
cp -p /usr/libexec/turing-screen-ctl "$B/turing-screen-ctl"
echo ====BACKUP====; sha256sum "$B/turing-screen" "$B/turing-screen.config" "$B/turing-screen-control.js" "$B/turing-screen-ctl"
echo ====LIVE====; sha256sum /usr/bin/turing-screen /etc/config/turing-screen /www/luci-static/resources/view/turing-screen/control.js /usr/libexec/turing-screen-ctl
echo ====STATE====; /usr/libexec/turing-screen-ctl status; echo
date '+%Y-%m-%d %H:%M:%S %z'; uname -a
