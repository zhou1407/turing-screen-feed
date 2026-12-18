# OpenWrt 构建、打包与安装

> **版本提示：** 本文主体写于 v1.0.0（单温度、整屏刷新、无 LuCI）。当前 v1.2.0 包版本已更新，新增大字四核分页、最多四路温度、`delta` 变化矩形刷新、LuCI 页面与 `turing-screen-ctl`；请以 [v1.2.0 发布记录](release-1.2.md) 和包内最终文件为准。旧文的 H69K 配置/版本/interval 数值仅代表当日基线。

本文面向要给一块图灵 3.5 寸屏（480×320，VID:PID `1a86:5722`，CDC-ACM）接入 OpenWrt 的读者。程序是纯用户态 C，只需要 Linux 的 `/proc`、`/sys`、termios 和 libm。

## 1. 选择架构并准备

在路由器上执行：

```sh
uname -m
cat /etc/os-release | head -n 5
opkg print-architecture 2>/dev/null | head   # 或用 apk --print-arch（apk 版本）
```

预编译产物在 `build/cross/<target>/turing-screen`（由 Zig 0.17.1 以 musl 目标构建；`file` 级别的检查见 [verification.md](verification.md)）：

| 路由器 CPU（`uname -m`） | 目录 | 格式 |
|---|---|---|
| x86_64 | `x86_64-linux-musl` | x86-64 小端 |
| aarch64 | `aarch64-linux-musl` | ARM64 小端 |
| armv7 / arm（硬浮点） | `arm-linux-musleabihf` | ARM 32 位小端硬浮点 |
| mipsel（mipsle） | `mipsel-linux-musleabi` | MIPS 32 位小端软浮点 |
| mips（大端） | `mips-linux-musleabi` | MIPS 32 位大端软浮点 |

五个二进制均为静态链接（无 PT_INTERP、无 PT_DYNAMIC），不依赖目标机的 libc 或动态加载器。**推荐仍然用与目标同版本同架构的 OpenWrt SDK 重新编译**：Zig 默认目标参数不等于你的 OpenWrt ABI/CPU 优化；上面这些只适合先做实测。若 CPU 是 ARM 软浮点、mips64、RISC-V 等未列出的类型，必须用第 3 节的 SDK/工具链重新编译。

## 2. 作为 OpenWrt 本地包构建（opkg / buildroot）

包目录是自包含的：`openwrt/package/turing-screen/`（Makefile、src、files）。支持传统 OpenWrt buildroot/SDK 的 Makefile 包格式。

### 2.1 在 OpenWrt 源码树内

```sh
cp -r turing-screen/openwrt/package/turing-screen <openwrt>/package/
cd <openwrt>
make menuconfig
#   Utilities -> turing-screen：选 M 生成安装包，或选 * 编入固件
make defconfig
make package/turing-screen/compile V=s
# 产物通常位于 bin/packages/<arch>/base/（或 packages/），可用 find 定位：
find bin -name 'turing-screen_*.ipk'
```

若只做包：`make package/turing-screen/compile V=s`。若编入固件，再执行 `make -j$(nproc)`。依赖是 `+kmod-usb-acm`，由 OpenWrt 包依赖系统自动处理。

### 2.2 用官方 SDK（不编译整个固件）

1. 从 OpenWrt 下载页选择与路由器**目标 target/subtarget 和版本一致**的 SDK（例如 mipsel_24kc 的 24.10.x SDK），在 64 位 Linux 上解压（`.tar.zst` 需要 zstd）。
2. 在 SDK 根目录执行：

```sh
./scripts/feeds update -a
./scripts/feeds install -a          # 让 kmod-usb-acm 等依赖可被识别
cp -r <本目录>/openwrt/package/turing-screen package/
make menuconfig                      # Utilities -> turing-screen 选 M（或 *）
make package/turing-screen/compile V=s
find bin -name 'turing-screen_*.ipk'
```

SDK 需要的宿主机依赖（gcc、make、gawk、libncurses、zstd 等）按官方 SDK 说明安装。若 `kmod-usb-acm` 报缺包，先完整执行 feeds 步骤。

> 新版使用 apk 的 OpenWrt 分支会由同一包定义产生 `.apk`（`apk add --allow-untrusted turing-screen_*.apk`）；本项目尚未实际跑过 OpenWrt SDK/buildroot 的包打包，也未通过 apk/opkg 安装；已在一台 H69K ImmortalWrt aarch64 上以手动放置静态二进制和 procd 服务完成实机运行（见 [router-h69k.md](router-h69k.md)）。因此打包安装步骤以所用版本的包管理器为准。可用 `find bin -name 'turing-screen_*'` 查看实际产物。

## 3. 不经包管理器：用 OpenWrt 工具链交叉编译

在 OpenWrt 源码树或 SDK 根目录，从工具链路径找出目标 gcc：

```sh
ls staging_dir/toolchain-*/bin/*-openwrt-linux-*-gcc
# 例：staging_dir/toolchain-mipsel_24kc_gcc-13.x_musl/bin/mipsel-openwrt-linux-musl-gcc
cd <本目录>/turing-screen
make native CC=<SDK绝对路径>/staging_dir/toolchain-.../bin/mipsel-openwrt-linux-musl-gcc
install -D -m 0755 build/native/turing-screen /tmp/turing-screen
```

根目录 [Makefile](../Makefile) 的 `native` 目标执行：

```text
$(CC) $(CFLAGS) $(LDFLAGS) -o build/native/turing-screen <7 个 .c> -lm
```

`CFLAGS` 默认 `-O2 -std=c11 -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -D_GNU_SOURCE`，可按需追加目标 CPU 选项。若改过 `CFLAGS` 请保留 `-D_GNU_SOURCE`。无需 autotools、pkg-config 或任何第三方库头文件（stb_truetype.h、font_data.h 都在 src 内）。

本机还可用 Zig 直接交叉编译：

```sh
zig cc -target aarch64-linux-musl -O2 -std=c11 -D_GNU_SOURCE -o turing-screen-aarch64 \
  openwrt/package/turing-screen/src/{main,screen,png,config,util,metrics,render}.c -lm
```

## 4. 路由器上安装与启动

### 4.1 用 ipk（推荐）

```sh
scp turing-screen_1.0.0-1_*.ipk root@192.168.1.1:/tmp/
ssh root@192.168.1.1
opkg update
opkg install /tmp/turing-screen_1.0.0-1_*.ipk
/etc/init.d/turing-screen enable
/etc/init.d/turing-screen start
logread -e turing-screen
```

包会自动安装/使用 `kmod-usb-acm`、程序、`/etc/init.d/turing-screen`、`/etc/config/turing-screen`、hotplug 脚本和字体许可。需要内核已有 USB 主机控制器驱动（`kmod-usb2`/`kmod-usb3` 等由具体硬件提供）、USB 端口供电足够（屏幕功耗较高时避免无源 hub）。

### 4.2 手动放置预编译二进制

以 mipsel 为例：

```sh
opkg update && opkg install kmod-usb-acm
scp build/cross/mipsel-linux-musleabi/turing-screen root@192.168.1.1:/usr/bin/turing-screen
scp openwrt/package/turing-screen/files/turing-screen.init root@192.168.1.1:/etc/init.d/turing-screen
scp openwrt/package/turing-screen/files/turing-screen.config root@192.168.1.1:/etc/config/turing-screen
scp openwrt/package/turing-screen/files/turing-screen.hotplug root@192.168.1.1:/etc/hotplug.d/tty/20-turing-screen
ssh root@192.168.1.1 "chmod 755 /usr/bin/turing-screen /etc/init.d/turing-screen /etc/hotplug.d/tty/20-turing-screen; /etc/init.d/turing-screen enable; /etc/init.d/turing-screen restart"
```

字体许可文件在 `files/licenses/`，如要再分发可复制到 `/usr/share/turing-screen/licenses/`。手动复制仅适用于已有 `/etc/rc.common`、procd 与 `/etc/hotplug.d/tty` 的常规 OpenWrt。

### 4.3 USB 识别检查

```sh
lsmod | grep -E 'cdc_acm|usbcore'
dmesg | tail -n 30               # 期望 cdc_acm ... ttyACM0: USB ACM device
ls /dev/ttyACM*
readlink -f /sys/class/tty/ttyACM0/device        # 上一级或上两级 idVendor/idProduct 应为 1a86 / 5722
cat /sys/class/tty/ttyACM0/device/../idVendor  2>/dev/null
cat /sys/class/tty/ttyACM0/device/../idProduct 2>/dev/null
ls -l /etc/init.d/turing-screen /etc/config/turing-screen
```

没有 `/dev/ttyACM*` 时先查 `dmesg`：内核未加载 `cdc_acm` 就安装 `kmod-usb-acm`；设备没枚举出来查 USB 主机控制器模块、线材与供电。自动选口只认 sysfs 里 VID:PID = `1a86:5722` 的 `ttyACM*`/`ttyUSB*`；若节点权限/路径特殊，可将 UCI 的 `port` 固定为 `/dev/ttyACM0`。

## 5. 在路由器上选择监控来源并配置

安装后先**只读枚举**（不会打开串口、不会改屏）：

```sh
turing-screen --list-ifaces
# * br-lan up 1000 Mbps
# * wan up 100 Mbps
# auto -> wan
turing-screen --list-temps
# * hwmon0/temp1_input 45.0 C cpu_thermal: Package id 0
# * thermal_zone0 52.0 C cpu-thermal
# auto -> hwmon0/temp1_input
```

把想看的接口名/sensor id 写入 UCI（不是写整行显示文字）：

```sh
uci set turing-screen.main.iface='wan'
uci set turing-screen.main.temp_source='thermal_zone0'
uci set turing-screen.main.show_memory='1'      # 0 关闭内存卡片
uci set turing-screen.main.show_threads='1'    # 0 关闭线程卡片
uci set turing-screen.main.top_n='5'           # 1..8
uci set turing-screen.main.interval='2'        # 秒，0.1..3600
uci set turing-screen.main.brightness='80'     # 0..100
uci commit turing-screen
/etc/init.d/turing-screen restart
logread -e turing-screen | tail
```

`service_triggers()` 注册了 config.change 触发器，通过 `uci commit` 修改也可触发 reload；无论哪种方式，新配置在服务重启后生效。`enabled '0'` 只影响启动，不删除配置。所有选项意义详见 [README](../README.md#5-配置)。

临时测试不改配置（前台、Ctrl-C 结束）：

```sh
turing-screen --iface eth0 --temp-source hwmon0/temp1_input --interval 2 --top 5
# 单次送屏并存证：
turing-screen --once --send --preview /tmp/ts.png --json > /tmp/ts.json
```

`--preview out.png` 不带 `--send` 是离线渲染，不开串口、不影响正在运行的守护进程显示（它们会竞争同一个 tty，测试时建议先 `/etc/init.d/turing-screen stop`，测完 `start`）。

## 6. 服务行为与日志

- `/etc/init.d/turing-screen` 使用 procd；守护进程 `-c /etc/config/turing-screen`，每 `interval` 秒采样→渲染→发送一帧（整屏 RGB565，307200 字节）。若 CPU 超过 16 个逻辑核，界面每个刷新周期自动轮换一页（如 `1-16/32`、`17-32/32`）；这也是纯软件行为，无需额外配置。JSON 日志始终含全部核。
- 上电/重启后服务启动；屏幕晚于服务出现时，会自动每 3 秒尝试打开端口；拔插后 tty 节点编号可能变化，`port auto` 会重新按 VID/PID 查找，或由 `/etc/hotplug.d/tty/20-turing-screen` 在 tty 加入时重启正在运行的服务。
- `logread -e turing-screen` 在守护启动时可见 `loaded config ...`、`starting monitor loop (...)`、`panel ready on /dev/ttyACM0 (480x320, invert=..., mirror=..., brightness=...)`；守护不会为每帧刷日志，`frame sent (...)` 是 `--once --send` 的单次日志。发送失败关闭设备并在 2 秒后重连。H69K 上实测守护日志停在 `panel ready` 是正常的，服务仍每轮送帧；`/etc/init.d/turing-screen running`、ubus 的 pid/respawn_count 与 `/proc/<pid>/fd` 可辅助排查。
- 串口波特率固定 115200 8N1，DTR/RTS 有效，无流控。这是 USB CDC 虚拟串口，整屏吞吐不受 115200 波特率线速限制，但也并非即时：Windows 主机向真实屏写 307200 字节约需 1.5 s（约 0.2 MB/s）。H69K 上 `interval 2` 的守护已实际持续运行并点亮（未单独计时其单帧耗时与最大刷新率）。因此 `interval` 小于实际单帧耗时时，刷新周期由屏/USB 决定，建议从默认 2 s 开始；循环不会积压过期帧。
- CPU 频率缺失显示未知时，可在路由器检查 `/sys/devices/system/cpu/cpu*/cpufreq/scaling_cur_freq`，或安装 SoC 对应的 cpufreq 内核模块。温度列表为空时检查 `kmod-hwmon-*` 或 thermal 驱动。

## 7. 常见显示/构建问题

| 现象 | 处理 |
|---|---|
| `no Turing display (USB 1a86:5722) found` | 先 `ls /dev/ttyACM*`、`dmesg`；装 `kmod-usb-acm`；确认 VID/PID；或显式设置 `port` |
| 串口能开但屏没有变化/白屏 | 检查供电与线材；守护看 `panel ready`、服务 running、pid/respawn_count 与 `/proc/<pid>/fd`（逐帧不刷日志，`frame sent` 仅单次模式），`--once --send --preview` 可单独验证；确认没有原厂软件/其他进程占用串口；调 `brightness`；试 `invert`/`mirror` |
| 界面上下颠倒或镜面 | 改 `invert`、`mirror` 各 0/1 组合，重启服务 |
| 网卡一直 0 或选错口 | 用 `--list-ifaces` 看实际名称并固定 `iface`；没有链路/驱动的接口显示 0 |
| 温度显示未知 | `--list-temps` 枚举；`/sys/class/hwmon`/`thermal_zone` 有可读 `temp*_input` 才会出现；固定具体 id |
| 看不到线程 | `show_threads` 是否 1；`top_n` 是否 ≥1；`/proc/<pid>/task` 需可读；守护以 root 运行 |
| OpenWrt 构建找不到 `rules.mk` | 必须在已 source 好 `.config` 的 OpenWrt/SDK 根目录下 `make package/turing-screen/compile V=s`，不要把包 Makefile 当独立 Makefile 直接运行 |
| musl 编译报 `_GNU_SOURCE`/termios 相关未声明 | 确保 `-D_GNU_SOURCE` 未被覆盖（根 Makefile 已加） |
| 架构不在预编译列表 | 用对应 SDK 的 `TARGET_CC` 重编（第 3 节） |
