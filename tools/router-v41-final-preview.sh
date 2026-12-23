#!/bin/sh
set -eu
/usr/libexec/turing-screen-ctl preview > /tmp/ts-v41-final-preview.txt
/usr/libexec/turing-screen-ctl status > /tmp/ts-v41-final-status.txt
wc -c /tmp/turing-screen-luci-preview.png
sha256sum /tmp/turing-screen-luci-preview.png /usr/bin/turing-screen /www/luci-static/resources/view/turing-screen/control.js /etc/config/turing-screen
cat /tmp/ts-v41-final-status.txt
echo
