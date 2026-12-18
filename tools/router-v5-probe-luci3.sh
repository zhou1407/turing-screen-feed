echo "pid="$(pidof turing-screen); echo "running_rc="; /etc/init.d/turing-screen running >/dev/null 2>&1; echo $?
ubus call service list '{"name":"turing-screen"}' | jsonfilter -e '@["turing-screen"].instances.*.pid' 2>&1 | head -3
echo "== theme html head classes =="; wget -qO- http://127.0.0.1/luci/ | head -c 600
echo; echo "== command availability =="; command -v pidof readlink base64 ucode jsonfilter
echo "== current cpu/mem =="; head -1 /proc/stat; grep -E "MemTotal|MemAvailable" /proc/meminfo