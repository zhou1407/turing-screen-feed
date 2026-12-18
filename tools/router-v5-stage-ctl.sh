#!/bin/sh
D=/tmp/ts-v12-stage
echo '=== status (staged helper, explicit overrides) ==='
TS_CTL_BIN=$D/turing-screen TS_CTL_PREVIEW=$D/ctl-preview.png sh $D/turing-screen-ctl status; echo rc=$?
echo '=== ifaces/temps ==='
TS_CTL_BIN=$D/turing-screen sh $D/turing-screen-ctl ifaces | tail -2; TS_CTL_BIN=$D/turing-screen sh $D/turing-screen-ctl temps | head -3
echo '=== preview ==='
TS_CTL_BIN=$D/turing-screen TS_CTL_PREVIEW=$D/ctl-preview.png sh $D/turing-screen-ctl preview > $D/ctl-preview.json 2>$D/ctl-preview.err; echo rc=$?; cat $D/ctl-preview.err; sha256sum $D/ctl-preview.png
wc -c $D/ctl-preview.json $D/ctl-preview.png
echo '=== unknown verb ==='; sh $D/turing-screen-ctl bogus; echo rc=$?
