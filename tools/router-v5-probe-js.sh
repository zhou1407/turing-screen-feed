grep -o "save(){[^}]*}" /www/luci-static/resources/uci.js | head -c 1500; echo
grep -o "apply(){[^}]*}" /www/luci-static/resources/uci.js | head -c 1500; echo
grep -o "set([^)]*)[^}]*}" /www/luci-static/resources/uci.js | head -c 1200; echo
grep -o "add:function[^}]*}" /www/luci-static/resources/poll.js | head -c 600; echo
cat /www/luci-static/resources/poll.js | head -c 2000
echo; grep -o "theme-dark[^,;]*" /www/luci-static/argon/js/*.js 2>/dev/null | head -5
ls /www/luci-static/argon/css 2>/dev/null | head