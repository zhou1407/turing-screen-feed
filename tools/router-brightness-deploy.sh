#!/bin/sh
set -eu
L=/tmp/ts-v411-stage
B=/root/ts-brightness-v4.1.1-backup
JS=/www/luci-static/resources/view/turing-screen/control.js
# Refuse to touch the production plugin unless the v4.1.0 rollback backup exists.
[ -f "$B/turing-screen" ] && [ -f "$B/turing-screen.config" ] && [ -f "$B/turing-screen-control.js" ] && [ -f "$B/turing-screen-ctl" ]
echo backup=$(sha256sum "$B/turing-screen" | awk '{print $1}') config=$(sha256sum "$B/turing-screen.config" | awk '{print $1}')
# Verify uploaded bytes against the final local artifacts before installation.
echo "b57ae53353f3dee06947852c3c85922bf9ebe230240f32317f7610b80cba1fda  $L/turing-screen" | sha256sum -c -
echo "6a809c9e3126ffe189257344a24ff24424ab99de5b233b5524df83cefa5912c7  $L/turing-screen-control.js" | sha256sum -c -
"$L/turing-screen" --version
# Off-screen dry run of the staged binary with the live config: no USB access or frame sent.
"$L/turing-screen" --config /etc/config/turing-screen --root / --once --json --preview /tmp/ts-v411-preinstall-preview.png --interval 0.3 > /tmp/ts-v411-preinstall.json 2>/tmp/ts-v411-preinstall.err
echo staged_dryrun_rc=$?
tail -n 2 /tmp/ts-v411-preinstall.err
# Atomic file replacement; no UCI setting is written.
cp $L/turing-screen /usr/bin/.turing-screen-v411.new && chmod 755 /usr/bin/.turing-screen-v411.new && mv -f /usr/bin/.turing-screen-v411.new /usr/bin/turing-screen
cp $L/turing-screen-control.js $JS.v411.new && chmod 644 $JS.v411.new && mv -f $JS.v411.new $JS
echo installed_hashes:
sha256sum /usr/bin/turing-screen $JS
/etc/init.d/rpcd reload
/etc/init.d/turing-screen restart
sleep 2
/usr/libexec/turing-screen-ctl status
echo
uci show turing-screen
echo installed_running=1
