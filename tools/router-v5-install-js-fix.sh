#!/bin/sh
set -e
mv /www/luci-static/resources/view/turing-screen/control.js.tmp /www/luci-static/resources/view/turing-screen/control.js
chmod 644 /www/luci-static/resources/view/turing-screen/control.js
sha256sum /www/luci-static/resources/view/turing-screen/control.js
