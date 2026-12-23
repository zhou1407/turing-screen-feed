# OpenWrt package (local source, no download).
# Copy this whole 'turing-screen' package directory into an OpenWrt buildroot:
#   openwrt/package/turing-screen/
# then run: make menuconfig  (Utilities -> turing-screen) && make package/turing-screen/compile V=s
include $(TOPDIR)/rules.mk

PKG_NAME:=turing-screen
PKG_VERSION:=4.1.1
PKG_RELEASE:=1
PKG_LICENSE:=MIT AND OFL-1.1
PKG_MAINTAINER:=turing-screen contributors

include $(INCLUDE_DIR)/package.mk

define Package/turing-screen
  SECTION:=utils
  CATEGORY:=Utilities
  TITLE:=Turing 3.5-inch USB display system monitor
  DEPENDS:=+kmod-usb-acm +luci-base
endef

define Package/turing-screen/description
  Userspace driver and system monitor for the Turing Smart Screen 3.5"
  (USB CDC-ACM 1a86:5722, 480x320 RGB565): large-type dashboard with
  density-matched CPU templates for 2/4/6/8 cores with one exact-threshold
  load-colored bar per core, selectable network interface, up to six
  simultaneous temperature sources in an adaptive layout, memory and read-write
  filesystem usage bars. Includes software rotation with native portrait layouts
  for 0/90/180/270 degree mounting, router-local wall clock from /etc/TZ, demand-driven
  USB hotplug, measured refresh pacing, incremental packed-rectangle refresh and a LuCI page.
endef

define Build/Prepare
	mkdir -p $(PKG_BUILD_DIR)
	$(CP) ./src/* $(PKG_BUILD_DIR)/
endef

TS_SOURCES:=main.c screen.c png.c config.c util.c metrics.c render.c
# pthread is musl libc-internal; add -pthread to both compile and link.

define Build/Compile
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_CPPFLAGS) -std=c11 -D_GNU_SOURCE -pthread -Wall -Wextra \
		-Wno-unused-function -Wno-unused-parameter \
		$(TARGET_LDFLAGS) -o $(PKG_BUILD_DIR)/turing-screen \
		$(addprefix $(PKG_BUILD_DIR)/,$(TS_SOURCES)) -lm
endef

define Package/turing-screen/install
	$(INSTALL_DIR) $(1)/usr/bin
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/turing-screen $(1)/usr/bin/turing-screen
	$(INSTALL_DIR) $(1)/etc/init.d
	$(INSTALL_BIN) ./files/turing-screen.init $(1)/etc/init.d/turing-screen
	$(INSTALL_DIR) $(1)/etc/config
	$(INSTALL_CONF) ./files/turing-screen.config $(1)/etc/config/turing-screen
	$(INSTALL_DIR) $(1)/etc/hotplug.d/tty
	$(INSTALL_BIN) ./files/turing-screen.hotplug $(1)/etc/hotplug.d/tty/20-turing-screen
	$(INSTALL_DIR) $(1)/etc/hotplug.d/usb
	$(INSTALL_BIN) ./files/turing-screen.hotplug $(1)/etc/hotplug.d/usb/20-turing-screen
	$(INSTALL_DIR) $(1)/usr/libexec
	$(INSTALL_BIN) ./files/turing-screen-ctl $(1)/usr/libexec/turing-screen-ctl
	$(INSTALL_DIR) $(1)/usr/share/luci/menu.d
	$(INSTALL_DATA) ./files/luci/luci-app-turing-screen.menu.json $(1)/usr/share/luci/menu.d/luci-app-turing-screen.json
	$(INSTALL_DIR) $(1)/usr/share/rpcd/acl.d
	$(INSTALL_DATA) ./files/luci/luci-app-turing-screen.acl.json $(1)/usr/share/rpcd/acl.d/luci-app-turing-screen.json
	$(INSTALL_DIR) $(1)/www/luci-static/resources/view/turing-screen
	$(INSTALL_DATA) ./files/luci/turing-screen-control.js $(1)/www/luci-static/resources/view/turing-screen/control.js
	$(INSTALL_DIR) $(1)/usr/share/turing-screen/licenses
	$(INSTALL_DATA) ./files/licenses/Rajdhani-OFL.txt $(1)/usr/share/turing-screen/licenses/
	$(INSTALL_DATA) ./files/licenses/JetBrainsMono-OFL.txt $(1)/usr/share/turing-screen/licenses/
endef

$(eval $(call BuildPackage,turing-screen))
