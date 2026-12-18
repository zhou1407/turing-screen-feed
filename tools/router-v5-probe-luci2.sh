echo "== exec ACL examples =="; grep -Rn '"exec"' /usr/share/rpcd/acl.d | head -20
echo "== luci-app-filebrowser ACL =="; cat /usr/share/rpcd/acl.d/luci-app-filebrowser.json | head -80
echo "== luci-app-oled ACL/menu =="; cat /usr/share/rpcd/acl.d/luci-app-oled.json 2>/dev/null | head -80; cat /usr/share/luci/menu.d/luci-app-oled.json 2>/dev/null | head -40
echo "== fs exec docs =="; grep -n "exec:" /www/luci-static/resources/fs.js | head; sed -n "1,40p" /www/luci-static/resources/fs.js
echo "== JS modules list =="; ls /www/luci-static/resources/ | grep -E "^(fs|poll|ui|uci|rpc|request|dom|luci|form|view|widgets)" | head -30
echo "== service callers sample =="; grep -Rn "fs.exec" /www/luci-static/resources/view/system/*.js | head -8