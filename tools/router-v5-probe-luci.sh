echo "== menu dir =="; ls /usr/share/luci/menu.d | head -12
echo "== sample menu =="; cat /usr/share/luci/menu.d/luci-app-argon*.json 2>/dev/null | head -40; ls /usr/share/luci/menu.d | grep -E "system|status|commands" | head
echo "== sample menu system =="; cat /usr/share/luci/menu.d/luci-mod-system.json | head -35
echo "== acl names =="; ls /usr/share/rpcd/acl.d | head -25
echo "== read ACL example =="; cat /usr/share/rpcd/acl.d/luci-mod-system.json | head -60
echo "== view example =="; ls /www/luci-static/resources/view/system | head -20; sed -n "1,70p" /www/luci-static/resources/view/system/system.js 2>/dev/null | head -70
echo "== uhttpd listen =="; grep -E "^[[:space:]]*(list listen|option [a-z_]+)" /etc/config/uhttpd | head -20
echo "== turing current =="; uci show turing-screen; echo; ls -l /etc/init.d/turing-screen /usr/libexec/rpcd 2>/dev/null | head -15
echo "== ubus =="; ubus -S list | head -30