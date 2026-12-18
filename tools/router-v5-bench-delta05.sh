#!/bin/sh
NAME="delta1-i05"; INTERVAL="0.5"; DELTA="1"
/etc/init.d/turing-screen stop >/dev/null 2>&1
sleep 1
TS_TRACE_FRAMES=1 /usr/bin/turing-screen --config /etc/config/turing-screen --interval "$INTERVAL" --delta "$DELTA" --json >/tmp/ts-bench-$NAME.out 2>/tmp/ts-bench-$NAME.err &
bp=$!
sleep 12
kill $bp 2>/dev/null
wait $bp 2>/dev/null
/etc/init.d/turing-screen start >/dev/null 2>&1
sleep 3
echo "=== $NAME interval=$INTERVAL delta=$DELTA ==="
grep 'turing-screen: frame ' /tmp/ts-bench-$NAME.err
echo '--- nonframe stderr ---'
grep -v 'turing-screen: frame ' /tmp/ts-bench-$NAME.err | head -8
echo '--- final runtime ---'
/usr/libexec/turing-screen-ctl status
logread | grep 'turing-screen\[' | tail -3
