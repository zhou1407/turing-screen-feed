#!/bin/sh
cp /tmp/ts-v12-stage/control.js /www/luci-static/resources/view/turing-screen/control.js.new && chmod 644 /www/luci-static/resources/view/turing-screen/control.js.new && mv /www/luci-static/resources/view/turing-screen/control.js.new /www/luci-static/resources/view/turing-screen/control.js && sha256sum /www/luci-static/resources/view/turing-screen/control.js
