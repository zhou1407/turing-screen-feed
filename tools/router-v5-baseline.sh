#!/bin/sh
cleanup() { /etc/init.d/turing-screen start >/dev/null 2>&1; }
trap cleanup EXIT HUP INT TERM
measure() {
  label="$1"; shift
  t0=$(cut -d" " -f1 /proc/uptime)
  "$@" >/tmp/tsv5-bench-out 2>/tmp/tsv5-bench-err
  rc=$?
  t1=$(cut -d" " -f1 /proc/uptime)
  awk -v l="$label" -v a="$t0" -v b="$t1" -v r="$rc" 'BEGIN{printf "%s rc=%d elapsed_ms=%.0f\n", l, r, (b-a)*1000}'
  cat /tmp/tsv5-bench-err
}
echo "installed_sha=$(sha256sum /usr/bin/turing-screen | cut -d" " -f1)"
/etc/init.d/turing-screen stop
sleep 1
/etc/init.d/turing-screen running; echo "running_after_stop_rc=$?"
measure dry_preview /usr/bin/turing-screen --once --interval 0.1 --preview /tmp/tsv5-bench.png
measure old_once_send_1 /usr/bin/turing-screen --once --json --interval 0.1 --port auto
measure old_once_send_2 /usr/bin/turing-screen --once --json --interval 0.1 --port auto
measure old_once_send_3 /usr/bin/turing-screen --once --json --interval 0.1 --port auto
echo "=== last json ==="; cat /tmp/tsv5-bench-out | cut -c1-420; echo
rm -f /tmp/tsv5-bench-out /tmp/tsv5-bench-err /tmp/tsv5-bench.png
cleanup; trap - EXIT; sleep 2
/etc/init.d/turing-screen running; echo "running_after_restart_rc=$?"
pgrep turing-screen | head -1