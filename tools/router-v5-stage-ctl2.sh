#!/bin/sh
D=/tmp/ts-v12-stage
sh -n $D/turing-screen-ctl && echo syntax_ok
TS_CTL_BIN=$D/turing-screen sh $D/turing-screen-ctl status
TS_CTL_BIN=$D/turing-screen TS_CTL_PREVIEW=$D/ctl-preview.png sh $D/turing-screen-ctl preview > $D/ctl-preview.json 2>$D/ctl-preview.err; echo preview_rc=$?; cat $D/ctl-preview.err
