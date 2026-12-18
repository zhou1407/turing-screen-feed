#!/bin/sh
# Remove only our staging and benchmark temporary files; keep live preview cache and rollback backup.
rm -rf /tmp/ts-v12-stage
rm -f /tmp/ts-bench-*.out /tmp/ts-bench-*.err /tmp/turing-screen-luci-check.err
echo '--- remaining turing/ts temp files ---'
ls -ld /tmp/ts-* /tmp/turing-screen* 2>/dev/null || true
echo '--- service ---'
/etc/init.d/turing-screen running; echo init_running=$?
/usr/libexec/turing-screen-ctl status
pid=$(pidof turing-screen | awk '{print $1}'); echo pid=$pid; readlink /proc/$pid/fd/3
echo '--- overlay free KB ---'; df -k /overlay | tail -n 1
echo '--- config hash/bin hash ---'; sha256sum /etc/config/turing-screen /usr/bin/turing-screen /www/luci-static/resources/view/turing-screen/control.js /usr/libexec/turing-screen-ctl