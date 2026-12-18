# Host build for turing-screen (Linux / OpenWrt / Windows via zig cc).
# Cross examples:
#   make CC=aarch64-openwrt-linux-musl-gcc
#   make CC=mipsel-openwrt-linux-musl-gcc
# Windows preview/COM-port host build:
#   make win ZIG=/path/to/zig
CC      ?= cc
ZIG     ?= zig
CFLAGS  ?= -O2 -std=c11 -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -D_GNU_SOURCE
THREAD_FLAGS ?= -pthread
LDLIBS  ?= -lm
PREFIX  ?= /usr/local
# Work from both the development checkout and the self-contained feed/release layout.
SRC_DIR := $(if $(wildcard openwrt/package/turing-screen/src),openwrt/package/turing-screen/src,package/turing-screen/src)
SRCS    := main.c screen.c png.c config.c util.c metrics.c render.c
SRC_PATHS := $(addprefix $(SRC_DIR)/,$(SRCS))
TARGET  := build/native/turing-screen
WIN_TARGET := build/win/turing-screen.exe

.PHONY: all native win install clean
all: native
native: $(TARGET)
$(TARGET): $(SRC_PATHS) $(SRC_DIR)/ts.h $(SRC_DIR)/stb_truetype.h $(SRC_DIR)/font_data.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(THREAD_FLAGS) $(LDFLAGS) -o $@ $(SRC_PATHS) $(LDLIBS) $(THREAD_FLAGS)
win:
	@mkdir -p $(dir $(WIN_TARGET))
	$(ZIG) cc -target x86_64-windows-gnu $(CFLAGS) $(LDFLAGS) -o $(WIN_TARGET) $(SRC_PATHS)
install: $(TARGET)
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 0755 $(TARGET) $(DESTDIR)$(PREFIX)/bin/turing-screen
clean:
	rm -rf build/native
