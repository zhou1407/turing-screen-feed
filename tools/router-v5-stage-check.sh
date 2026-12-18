#!/bin/sh
set -e
cd /tmp/ts-v12-stage
ls -l turing-screen turing-screen-ctl | cat
sha256sum turing-screen turing-screen-ctl
/tmp/ts-v12-stage/turing-screen --version
sh -n turing-screen-ctl && echo ctl_syntax_ok
for f in *.json; do jsonfilter -e '@' < $f >/dev/null && echo json_ok:$f; done
