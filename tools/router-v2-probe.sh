#!/bin/sh
echo '--- df ---'; df -k 2>/dev/null || df
echo '--- mounts ---'; cat /proc/mounts
echo '--- uci state ---'; uci show turing-screen
echo '--- meminfo ---'; head -n 5 /proc/meminfo
echo '--- ls tmp ---'; ls -ld /tmp/turing-screen* 2>/dev/null || true