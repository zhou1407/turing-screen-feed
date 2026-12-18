# H69K（RK3568）ImmortalWrt 实机部署记录

> **历史阶段：** 本文记录 v1.0.0 首次实机部署（02:55–03:00），其中外观、单温度与 interval 2 s 已由 v1.2.0 更新。当前大字四温、LuCI真实保存、0.5 s 增量刷新、最终 PID/配置/回退见 [v1.2.0 发布记录](release-1.2.md)；原始证据在 `tests/router-v5/`。

记录时间：2026-12-19 02:55–03:00（Asia/Shanghai）。目标由用户提供并授权通过 SSH 部署；登录密码仅由用户提供、只在本次会话的进程环境中使用，没有写入源码、配置、归档或本记录。

## 1. 实机环境与 USB 识别

| 项目 | 实机结果 |
|---|---|
| 地址 / 主机名 | `192.168.2.1` / `H69K` |
| 系统 | ImmortalWrt SNAPSHOT `r0-fe797761`，`OPENWRT_BOARD=rockchip/armv8`，`OPENWRT_ARCH=aarch64_generic` |
| 内核 / 架构 | `Linux H69K 6.18.66 aarch64 GNU/Linux`；`uname -m` 为 `aarch64` |
| CPU | RK3568，`/proc/cpuinfo` 4 个 ARMv8 逻辑核（CPU part 0xd05） |
| 内存 | `MemTotal` 4026932 kB |
| 包管理 | `/usr/bin/apk` 存在，`opkg` 不存在；本次为手动放置文件，没有生成或安装 apk 包 |
| 屏幕 | `lsusb` Bus005 Device002 `1a86:5722 QinHeng Electronics UsbMonitor`；sysfs manufacturer=`Turing`, product=`UsbMonitor` |
| 串口归属 | `/dev/ttyACM0` → `/sys/devices/platform/fd8c0000.usb/usb5/5-1/5-1:1.0`，driver=`cdc_acm`，父设备 `idVendor=1a86`, `idProduct=5722` |
| 易混淆的节点 | `/dev/ttyUSB0..6` 属于 `0e8d:7127` MediaTek USB DATA CARD，由 option 驱动提供，不能用来送屏 |
| 内核模块 | `dmesg`：`cdc_acm 5-1:1.0: ttyACM0: USB ACM device`；模块已在 ROM 中，无需额外安装 |
| 初始安装状态 | 不存在 `/usr/bin/turing-screen`、`/etc/init.d/turing-screen`、`/etc/config/turing-screen`、`/etc/hotplug.d/tty/20-turing-screen`，没有既有 turing-screen 进程 |

结论：标准 USB CDC-ACM 路径在路由器上无需改内核即可枚举屏幕；自动选口按 sysfs VID/PID 找到 `/dev/ttyACM0`。

## 2. 实机上枚举监控来源

`tests/router/stage-enum.txt` 保存了原样输出。枚举时点 `--list-ifaces`：

| 接口 | operstate | speed sysfs | 说明 |
|---|---|---|---|
| `br-lan` | up | 1000 Mbps | 本次使用的默认监控接口；LAN 聚合（eth1/eth2/WLAN） |
| `eth1` | up | 1000 Mbps | 已连接，桥接成员 |
| `eth0` | down | unknown | UCI 名为 wan，当前未插/无载波 |
| `eth3` | unknown | unknown | FM350 4G；IPv4 默认路由经 eth3，若要监控蜂窝上行可选它 |
| `WLAN-2.4G` / `WLAN-5G` | up | unknown | 无线接口，均桥接到 br-lan |
| `eth2` | down | unknown | 网桥成员，无载波 |

`--list-ifaces` 的启发式 auto 当时选了 `WLAN-5G`，不等于用户想要的口径。因此本次明确配置稳定可用的 `br-lan`（吞吐含经网桥转发的流量，并非只算 WAN 出口）。要改看蜂窝出口可把 `iface` 设为 `eth3`；要改看有线 LAN 某成员可设 `eth1`。链路速率 `unknown` 时不虚构速率，但 RX/TX 仍按该接口的真实计数器展示。

当时 `--list-temps` 的真实候选（数值随负载变化）：

| temp_source | 约读数 | 标签 |
|---|---|---|
| `hwmon0/temp1_input` | 45.6 °C | `cpu_thermal: temp1`；项目选中它作为 CPU 温度 |
| `hwmon1/temp1_input` | 42.5 °C | `gpu_thermal: temp1` |
| `hwmon3/temp1_input` | 44.0 °C | `mt7915_phy0: temp1`（无线 PHY） |
| `hwmon4/temp1_input` | 44.0 °C | `mt7915_phy1: temp1`（无线 PHY） |
| `thermal_zone0` | 45.6 °C | `cpu-thermal` |
| `thermal_zone1` | 42.5 °C | `gpu-thermal` |

该时点 auto 选 `hwmon0/temp1_input`；本次仍明确写入该 id，避免以后评分改变影响口径。

## 3. 部署文件与当前配置

SFTP 子系统在该 Dropbear 上没有开放；改用同一个密码认证 SSH 通道上传并校验。aarch64 静态二进制大小 **2870936 B**，本地与设备 `/usr/bin/turing-screen` 的 SHA-256 都是 `72af37def12d0c12ecc4a1e5920905333b01b254d3c0fc85e51c558fbedbbd6a`。

| 设备路径 | 权限 | 说明 |
|---|---|---|
| `/usr/bin/turing-screen` | 0755 | Zig musl 静态 aarch64 构建，不依赖 glibc |
| `/etc/init.d/turing-screen` | 0755 | procd 服务，`respawn 3600 5 0`，开启 stdout/stderr 到日志 |
| `/etc/config/turing-screen` | 0600 | 实机 UCI 配置 |
| `/etc/hotplug.d/tty/20-turing-screen` | 0755 | ttyACM*/ttyUSB* add 时，若服务 running 则 restart |
| `/usr/share/turing-screen/licenses/` | 0644 | 两个 OFL 字体许可 |
| `/usr/share/turing-screen/config.installed` | 0600 | 部署时配置副本 |
| `/etc/rc.d/S95turing-screen`, `/etc/rc.d/K10turing-screen` | 链接 | `/etc/init.d/turing-screen enable` 已建立开机启动 |

```sh
# /etc/config/turing-screen 关键值（enabled=1，端口仍自动按 VID/PID 识别）
turing-screen.main.port='auto'
turing-screen.main.iface='br-lan'
turing-screen.main.temp_source='hwmon0/temp1_input'
turing-screen.main.brightness='80'
turing-screen.main.interval='2'
turing-screen.main.show_memory='1'
turing-screen.main.show_threads='1'
turing-screen.main.top_n='5'
turing-screen.main.invert='0'
turing-screen.main.mirror='0'
```

选择理由：4 核实测占用量有限，Top 5 比默认 Top 3 多显示一个最忙线程；内存、线程全开；2 秒采样窗口与守护刷新目标保持默认；屏幕方向为出厂横屏正向。

## 4. 启动、日志与人工确认

启动前只在路由器上跑过 `--list-ifaces`、`--list-temps` 和无 `--send` 的 `--once --preview`/`--json` 干跑，没有先向物理屏写数据。启动后：

```text
turing-screen: loaded config /etc/config/turing-screen
turing-screen: starting monitor loop (iface=br-lan temp=hwmon0/temp1_input interval=2.00s)
turing-screen: panel ready on /dev/ttyACM0 (480x320, invert=0, mirror=0, brightness=80%)
```

- procd `ubus call service list '{"name":"turing-screen"}'`: `running=true`, `pid=19658`, `respawn_count=0`；`/etc/init.d/turing-screen running` 返回 0。
- `/proc/19658/fd/3 -> /dev/ttyACM0`；进程唯一线程 `State: S (sleeping)`，`VmRSS=2432 kB`；`respawn_count=0`。
- 第一次观察后间隔 5 秒复查：同一 PID、服务仍 running；`/proc/19658/stat` 的 utime/stime 从 `31/83` 增到 `35/90`（共 +11 clock ticks），voluntary context switches 8337→9561，说明循环在继续采样/刷新而非停住。
- 该内核未提供 `/proc/19658/io`（读取报 no such file），所以没取得 wchar 字节计数；守护也不为每帧打 `frame sent` 日志（只有单次模式会打），因此刷新证据是同一进程持续增长 CPU 时间 + fd 指向 tty + 用户目视。未抓 USB 包，也没有声称逐帧/逐像素程序化验证。
- 通知使用者观察后，其确认：「正常显示彩色监控仪表盘」。这是 H69K 的真实屏幕，不是 Windows 主机或测试夹具。

真实数据干跑示例（`--root` 未指定，直接读路由器 `/proc`、`/sys`；数值为瞬时值）：

| 字段 | 启动前一次离屏采样 | 守护运行中再次干跑采样 |
|---|---|---|
| 主机/核心 | H69K，4 核 | H69K，4 核 |
| 每核占用 % | 3.00 / 3.92 / 1.98 / 1.00 | 6.00 / 1.98 / 3.00 / 3.00 |
| 每核频率 MHz | 816 / 816 / 816 / 816 | 816 / 816 / 816 / 816 |
| 平均占用 % | 2.48 | 3.50 |
| br-lan RX / TX | 151.2 / 53.3 B/s | 130.6 / 85.1 B/s |
| 温度 | 44.375 °C，hwmon0/temp1_input | 44.375 °C，同源 |
| 内存 | 已用 261168 kB / 4026932 kB，6.49% | 264332 kB，6.56% |
| Top 线程 | turing-screen 2.96%，sugov:0 0.99%，hostapd 0.99% 等 | sugov:0 1.98%，turing-screen 1.98%，napi/phy0-0 0.99% 等 |

设备实机预览保存在 `tests/router/router-preview.png`（480×320），这是设备渲染取回的 PNG，不是屏摄。

## 5. 日常调整与回退

以下为后续可选操作，本次未修改监控来源，也未实际执行回退：

```sh
# 例如改看 4G 上行、GPU 温度、改成 Top 8、关闭内存卡片
uci set turing-screen.main.iface='eth3'
uci set turing-screen.main.temp_source='hwmon1/temp1_input'
uci set turing-screen.main.top_n='8'
uci set turing-screen.main.show_memory='0'
uci commit turing-screen
/etc/init.d/turing-screen reload      # 或 restart；先 --list-ifaces/--list-temps 看实际名称
logread -e turing-screen | tail

# 完整回退（会停止并删除本次部署的文件；本次尚未执行）
/etc/init.d/turing-screen stop
/etc/init.d/turing-screen disable
rm -f /usr/bin/turing-screen /etc/init.d/turing-screen /etc/config/turing-screen /etc/hotplug.d/tty/20-turing-screen
rm -rf /usr/share/turing-screen
```

部署结束后我的 `/tmp/turing-screen-stage` 暂存文件已删除，系统服务保留运行。此次没重启路由器，因此开机启动仅由 `enable` 的 rc.d 链接、procd 配置与运行中的服务间接佐证，未做真实断电重启验证；hotplug 脚本安装并语法正确，但未拔插屏幕做动态触发测试；OpenWrt SDK/apk 打包仍未实际执行。
