#!/bin/sh
D=/tmp/ts-v2-stage
TS_CTL_BIN=$D/turing-screen $D/turing-screen-ctl status
echo rc=$?
TS_CTL_BIN=$D/turing-screen $D/turing-screen-ctl disks | head -n 5
echo rc=$?
TS_CTL_BIN=$D/turing-screen $D/turing-screen-ctl preview >/tmp/ts-v2-stage/ctl-preview.json 2>/tmp/ts-v2-stage/ctl-preview.err
echo preview-rc=$?
wc -c /tmp/ts-v2-stage/ctl-preview.json /tmp/turing-screen-luci-preview.png
tail -n 1 /tmp/ts-v2-stage/ctl-preview.json | head -c 300
echo
tail -n 2 /tmp/ts-v2-stage/ctl-preview.err
