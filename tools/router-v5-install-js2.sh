#!/bin/sh
set -e
mv /www/luci-static/resources/view/turing-screen/control.js.tmp /www/luci-static/resources/view/turing-screen/control.js
chmod 644 /www/luci-static/resources/view/turing-screen/control.js
mv /usr/libexec/turing-screen-ctl.tmp /usr/libexec/turing-screen-ctl
chmod 755 /usr/libexec/turing-screen-ctl
sh -n /usr/libexec/turing-screen-ctl && echo syntax_ok
sha256sum /www/luci-static/resources/view/turing-screen/control.js /usr/libexec/turing-screen-ctl
