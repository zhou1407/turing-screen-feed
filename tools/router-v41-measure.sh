#!/bin/sh
set -eu
snap(){ label=$1; set -- $(cut -d' ' -f1 /proc/uptime); echo SNAP $label $1; for i in br-lan WLAN-5G WLAN-2.4G eth0 eth1 eth2 eth3; do set -- $(cat /sys/class/net/$i/statistics/rx_bytes) $(cat /sys/class/net/$i/statistics/tx_bytes); echo "NET $label $i $1 $2"; done; }
N=1
while [ $N -le 3 ]; do
  snap before$N
  /usr/bin/turing-screen --config /etc/config/turing-screen --root / --once --json --interval 2 --preview /tmp/ts-v41-measure-$N.png > /tmp/ts-v41-measure-$N.json 2>/tmp/ts-v41-measure-$N.err
  snap after$N
  cat /tmp/ts-v41-measure-$N.json
  echo
  N=$((N+1))
done
echo