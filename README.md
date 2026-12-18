# turing-screen 2.0.0 — 图灵智显 3.5″ USB 小屏 OpenWrt 驱动与监控

> **本项目由 DeepSeek 完成设计、实现与验证（2026-12-19）。**
> Designed, implemented and verified by **DeepSeek**. 第三方字体与 stb_truetype 的原有版权/许可证保留，见 [NOTICE](NOTICE) 与 [LICENSE](LICENSE)。

图灵智显 3.5 英寸屏幕（USB `1a86:5722`，480×320 RGB565）的纯用户态驱动与系统监控。一个静态 C11 程序直接经 Linux CDC-ACM 串口驱动屏幕，**无需 Windows、.NET、GDI+ 或厂商后台服务**；带 UCI、procd、USB/tty hotplug 和 LuCI 控制页。已部署并实际运行于 **H69K（RK3568，4 核 ARMv8，ImmortalWrt SNAPSHOT，Linux 6.18 aarch64）**。

![H69K real four-temperature dashboard with CPU/memory/disk bars](docs/images/router-v2-h69k.png)

*H69K 真实采样的 v2 离屏渲染：CPU 每核大字 + 占用/相对频率双柱条，CPU/GPU/WiFi0/WiFi1 四温，MEM/DISK 使用率柱条，网口大字。设备发出的原始 RGB565 帧与预览同源。*

## 功能

- **可读的大字布局**：CPU 每页最多 4 核（4 核 2×2；1–2 核一行/两列；>4 核自动轮换，如 `CPU 1-4 / 32`、`CPU 29-32 / 32`）；显示每核占用百分比、MHz/GHz 和占用/频率柱条。JSON 始终包含全部逻辑核（最多 64）。
- **柱状图**：CPU 占用柱条为 0–100% 绝对刻度，频率细条以最高频率归一并带 USE/FREQ 图例；内存、磁盘卡片显示百分比和 0–100% 用量柱条，刻度 25/50/75%。温度、网络是不同量纲，保持大数字，不画误导性的满条。
- **多温度**：枚举 `hwmonN/tempM_input` 与 `thermal_zoneN`，LuCI 可同时勾选 1–4 个（如 CPU、GPU、网卡 WiFi PHY、板温）。短名与实时温度同时显示；非法/缺失项跳过并告警，全无效回退 `auto`，完全无传感器时显示 `NO TEMP`/`--`，其余卡片继续。
- **硬盘空间替代线程显示已生效**：已移除线程采集、线程卡片、`top_n`/`show_threads` 控件和 JSON 字段。默认 `disk=auto` 选择可写的持久文件系统 `/overlay`（H69K 为 f2fs），显示挂载点、已用/总量、已用百分比及柱条；可枚举其他挂载点（如 `/data`、`/mnt/usb`）。`/rom`、`/`、tmpfs 等伪/只读挂载不会误当 auto 候选。
- **网络可选**：`--list-ifaces` 枚举；保留 RX/TX 实时速率与链路速率。H69K 的 `auto` 可能选无线 `WLAN-5G`，推荐显式选 `br-lan`；想看 4G 上行可选 `eth3`，有线 LAN 可选 `eth1`。
- **实测驱动的刷新节奏**：守护测量稳态渲染+发送耗时（最近 32 个样本）和整帧耗时。LuCI 的输入下限随之变为约 0.13–0.18 s（动态），没有人为上限；更低的值拒绝写入且不重启。可关闭增量刷新，此时下限为约 1.8 s 的整帧耗时。
- **半周期错相**：送屏在 `origin + kT`，采样线程在 `origin + (k+0.5)T`，显示端读最近完整快照。首次整帧传输可超过周期时允许预热跳拍，之后按目标周期重排，不积压、不补发突发帧。
- **增量刷新**：首帧整屏 480×320（307,200 字节像素 + 6 字节头）；后续将新旧帧划分为 16×8 单元，合并成不相交的脏矩形，逐块发送 `opcode 197` 头 + packed RGB565 像素。相同帧不发送。
- **USB 热插拔按需启停**：仅当严格探测到 `1a86:5722` 的 tty（H69K `/dev/ttyACM0`）才由 init 启动 procd 实例；屏幕不在时没有采样线程或占用串口的进程，不忙轮询。内核 hotplug 的 tty/USB add/remove 事件启停服务。来自 4G 模块 `0e8d:7127` 的 `ttyUSB0…6` 不匹配。
- **LuCI**：服务 → 图灵智显屏幕。实时干跑预览、启停、亮度、网口、磁盘、1–4 个温度、内存/磁盘卡片、增量刷新、朝向、刷新间隔、串口。显示服务 PID/设备/USB 和实测下限；保存经 `uci.save/apply` 由 procd 重启一次。
- **兼容迁移**：旧 v1.2 配置保留亮度/网口/温度/间隔/朝向等；v2 首次运行忽略 `show_threads`/`top_n` 并告警；从页面保存会移除这两个旧键。

### 更多实际预览

![Four temperatures, eight cores page one, disk usage 79%](docs/images/layout-8cores-four-temp.png)
![32-core tail page, two temperatures](docs/images/layout-32cores-tail.png)

## 安装

### A. OpenWrt / ImmortalWrt feed（从源码构建）

仓库根目录就是 feed：`package/turing-screen/Makefile` 含包定义、源码与文件，不下载任何预编译物。

```sh
# 在 OpenWrt 或 ImmortalWrt 源码树中
echo 'src-link turing-screen /absolute/path/to/turing-screen-feed' >> feeds.conf
./scripts/feeds update turing-screen
./scripts/feeds install turing-screen
make menuconfig     # Utilities -> turing-screen  （选中 M 或 *）
make package/turing-screen/compile V=s
```

也可以把本仓库的 `package/turing-screen` 整个复制到 buildroot 的 `package/` 下后编译。依赖 `kmod-usb-acm`、`luci-base`，使用 buildroot 的 `TARGET_CC` 针对目标 libc 编译；包没有额外运行时库依赖，只链接 libc、libm 与 pthread。生成 `.apk` 或 `.ipk` 的包名/文件位置以你使用的 OpenWrt 版本输出为准。

**构建验证边界**：源码已用 Zig 0.17.1 对 `x86_64-linux-musl`、`aarch64-linux-musl`、`arm-linux-musleabihf`、`mipsel-linux-musleabi`、`mips-linux-musleabi` 与 Windows x86_64 实际编译通过（Linux 产物为静态 ELF）。H69K 的安装是把 aarch64 静态二进制和文件原子复制到目标路径；**没有在这台机器上跑完整的 OpenWrt buildroot/SDK，也没有从 GitHub 实机执行 feeds install**，首次用你的 SDK 构建请保留 `V=s` 日志。

### B. 直接用预编译静态二进制（aarch64 musl / H69K 等）

发布归档 [dist/turing-screen-2.0.0.tar.gz](dist/turing-screen-2.0.0.tar.gz) 含五个架构静态 ELF、Windows 测试 exe、包源文件、许可与文档。设备上需 `cdc_acm`（`kmod-usb-acm`）和 `luci-base`：

```sh
# 从归档解出后，在 aarch64 设备上（假设已 scp 到 /tmp/turing-screen-2.0.0.tar.gz）
cd /tmp && tar -xzf turing-screen-2.0.0.tar.gz && cd turing-screen-2.0.0
PKG=package/turing-screen; BIN=bin/aarch64-linux-musl/turing-screen
mkdir -p /usr/share/luci/menu.d /usr/share/rpcd/acl.d /www/luci-static/resources/view/turing-screen /usr/share/turing-screen/licenses
cp $BIN /usr/bin/turing-screen
cp $PKG/files/turing-screen.init /etc/init.d/turing-screen
cp $PKG/files/turing-screen.config /etc/config/turing-screen
cp $PKG/files/turing-screen.hotplug /etc/hotplug.d/tty/20-turing-screen
cp $PKG/files/turing-screen.hotplug /etc/hotplug.d/usb/20-turing-screen
cp $PKG/files/turing-screen-ctl /usr/libexec/turing-screen-ctl
cp $PKG/files/luci/luci-app-turing-screen.menu.json /usr/share/luci/menu.d/luci-app-turing-screen.json
cp $PKG/files/luci/luci-app-turing-screen.acl.json /usr/share/rpcd/acl.d/luci-app-turing-screen.json
cp $PKG/files/luci/turing-screen-control.js /www/luci-static/resources/view/turing-screen/control.js
cp $PKG/files/licenses/*.txt /usr/share/turing-screen/licenses/
chmod 755 /usr/bin/turing-screen /etc/init.d/turing-screen /etc/hotplug.d/*/20-turing-screen /usr/libexec/turing-screen-ctl
/etc/init.d/rpcd reload   # 使新 ACL 生效；必要时刷新 LuCI
/etc/init.d/turing-screen enable && /etc/init.d/turing-screen start
```

上面的手工安装等价于 H69K 现场流程（没有安装 opkg/apk 包）；它会覆盖默认配置，已有定制请先备份 `/etc/config/turing-screen`。最稳妥的是用上面的 feed 打包，能处理包管理/权限和升级。H69K 现场详细记录见 [docs/router-h69k.md](docs/router-h69k.md) 与 [docs/release-2.0.md](docs/release-2.0.md)。

## 配置（`/etc/config/turing-screen`）

| 选项 | 默认 | 说明 |
|---|---|---|
| `enabled` | `1` | 0 时不启动、不占串口；保存页面设置不会启动进程。 |
| `port` | `auto` | 严格查 `1a86:5722` 的 `/dev/ttyACM*`/`ttyUSB*`；也可固定 `/dev/ttyACM0`。 |
| `iface` | `auto` | `--list-ifaces` 枚举；生产推荐明确填 `br-lan` 等。 |
| `temp_source` | `auto` | 1–4 个 id，逗号分隔字符串或 UCI list。 |
| `brightness` | `80` | 0–100%，映射原厂 0–255 背光寄存器。 |
| `interval` | `2` | 目标刷新+采样周期秒，有限正数；LuCI 按实测下限校验；CLI/守护本身不强制人为下限。 |
| `show_memory` | `1` | 内存卡片开关；关闭仅隐藏，JSON 仍采集。 |
| `show_disk` | `1` | 磁盘空间卡片和柱条开关。 |
| `disk` | `auto` | `--list-disks` 的挂载点；H69K 枚举出 `/overlay`（auto，13.8%）与 `/` overlay。 |
| `invert` / `mirror` | `0` | 厂商扫描方向/镜像修补。 |
| `delta` | `1` | 首帧后只发变化矩形；0 为每帧整屏。 |

```sh
# 设备上的常用操作
/usr/bin/turing-screen --list-temps      # 枚举温度来源与当前读数/短标签
/usr/bin/turing-screen --list-ifaces     # 枚举网口、状态、链路、auto 选择
/usr/bin/turing-screen --list-disks      # 枚举可写持久文件系统及用量
uci get turing-screen.main.interval
uci set turing-screen.main.interval='0.5'   # 不能低于 LuCI 实测下限
uci set turing-screen.main.temp_source='hwmon0/temp1_input,hwmon1/temp1_input,hwmon3/temp1_input,hwmon4/temp1_input'
uci set turing-screen.main.disk='auto'; uci commit turing-screen
/etc/init.d/turing-screen reload
logread | grep turing-screen
```

也可以在 LuCI → 服务 → 图灵智显屏幕 中全部用界面操作。热插拔由 `/etc/hotplug.d/tty/20-turing-screen` 与 `/etc/hotplug.d/usb/20-turing-screen` 两个安装点对同一探测脚本调用；新增/移除非目标 tty 不改变目标服务。

## 刷新策略（v2 核心变化）

1. 启动后在 `origin` 做一次速率基线采样；首屏是整屏，必须完整送达才计入 `full_frames`。首次整帧约 **1.77–1.80 s**。
2. 增量稳态帧的刷新耗时 = 本次 `render` 时间 + `send` 时间（包含实际写串口和协议等待），取最近 32 个成功稳态帧的均值，写入 `/tmp/turing-screen-refresh.json`；LuCI 经 ctl 只信任 `pid` 等于当前服务进程的这份统计。
3. `delta=1` 时 UI 下限 = `ceil(avg_refresh_ms)/1000` 秒，`delta=0` 时用 `avg_full_refresh_ms`。页面每 5 秒轮询状态、重启后显示等待测量，不把首帧塞进稳态均值；低于下限的提交在浏览器校验阶段拒绝，不写配置、不重启。
4. 调度为固定实例原点：显示 tick `kT`，采样 `(k+0.5)T`。慢首帧/重连后的整帧可能跨过后续 tick，此时按周期跳过已错过的槽，不补发、不积压，恢复稳态后相位重新落在目标格点。

H69K 实测（详见 release notes）：稳态增量 74–185 ms、均值约 113–144 ms，更新 7–18 个矩形/2,816–9,088 像素（约整屏的 1.8–5.9%）；整屏约 1.78 s。目标 0.5 s 下稳态连续按 0.500 s tick 输出，实际显示刷新率约 2 帧/秒，而非仅把设置数字改小。

## CLI 摘要

完整 `--help` 可运行查看。常用：`--config FILE`、`--root DIR`（夹具根）、`--once`、`--preview OUT.png`（无 `--send` 时是干跑，不碰屏）、`--send`、`--json`、`--iface NAME`、`--temp-source IDS`、`--disk MOUNT`、`--brightness N`、`--interval SEC`、`--show-memory 0|1`、`--show-disk 0|1`、`--delta 0|1`、`--cpu-first N`、`--stats-file FILE`、`--list-temps`、`--list-ifaces`、`--list-disks`、`--find-panel`、`--wait-panel MS`、`--invert/--mirror`。

`--json` 顶层：`hostname`, `uptime_sec`, `cpu{ncpu,shown,avg_usage,cores[{usage,freq_mhz}],page_first}`, `net{iface,present,rx_bps,tx_bps,link_mbps,up}`, `temp{valid,id,short_label,label,temp_c}`（向后兼容的第一项）, `temps[{valid,id,short_label,label,temp_c}]`, `mem{total_kb,available_kb,used_kb,used_pct}`, `disk{valid,mount,source,fstype,total_kb,available_kb,used_kb,used_pct}`。**没有 `threads`。** `cores` 始终全核；`page_first` 是当前页起始核的零基索引。

## 目录

```text
package/turing-screen/
  Makefile                    OpenWrt/ImmortalWrt 包定义（源码直编）
  src/                        纯 C11 驱动、采集、渲染、PNG、协议与字体数据
  files/turing-screen.init    procd 按需门控
  files/turing-screen.hotplug tty/usb 同一事件处理
  files/turing-screen-ctl     受限 JSON 控制助手
  files/turing-screen.config  v2 默认 UCI
  files/luci/                 JS 视图、ACL、menu
  files/licenses/             Rajdhani、JetBrains Mono OFL 原文
docs/protocol.md              厂商协议、引用行号、字节级帧格式、本项目实现
docs/release-2.0.md           本版改动、设计、H69K 证据与限制
docs/router-h69k.md           H69K 实机记录
docs/verification.md          历史 v1.0 验证（已被 v1.2/v2 取代）
tests/fixture_feed.mjs        Linux /proc + /sys 夹具（1–64 核、6 温度、5 文件系统）
tests/output-v2/              最终 v2 布局/JSON/回退回归产物
dist/                         发布归档（含源码、文档与预编译产物）
tools/                        实机 SSH、浏览器验证与构建辅助脚本（不含凭据）
```

## 验证结果与限制（读之前先看）

- 已在 H69K 上真实采集、驱动、显示并通过 LuCI 浏览器保存生效；用户此前已确认真实屏 v1.2 大字四温显示。v2 的 H69K 真机数据、离屏预览与浏览器截图已验证；自动长任务运行期间不能交互征询，v2 新画面的用户目视确认未取得，记录于 release notes。
- 协议来自 `35inchNEW.rar` 中 .NET 程序的反编译交叉核对；只实现并发送已验证的镜像、方向、亮度、整屏/矩形像素命令，未猜写未知命令。没有厂商屏固件回读/抓包仪器；颜色/像素一致性通过预览同源与用户目视，不是逐像素抓屏仪验证。
- 没有跑完整 OpenWrt SDK/buildroot；没有自动测试真实断网/断电瞬间掉线（断的是 cdc_acm 绑定，等价触发 tty remove/add 热插拔）。
- 任意环境下 auto 选网口/温度/磁盘都是启发式，不是硬件语义理解；H69K 已显式配置 `br-lan`、四项温度、磁盘 `/overlay`。无线链路速率驱动报告 unknown 属正常。
- `avg_refresh_ms` 随变更面积和系统负载波动，是最近 32 个真实稳态帧的均值，不是固定规格；下限页面每 5 秒轮询更新。首帧整屏约 1.78 s 是预热，出现新进程后会等待稳态统计再施下限。
- Windows 仅用于反向分析/本机验证与夹具预览；OpenWrt 产物不依赖 Windows。厂商原始 UsbMonitor 程序及解包二进制不随仓库再分发。

## 许可与署名

见 [LICENSE](LICENSE)（MIT）与 [NOTICE](NOTICE)。**由 DeepSeek 完成**；stb_truetype 为 public domain/MIT，Rajdhani 与 JetBrains Mono 为 SIL OFL 1.1（上游版权、许可证全文随包保留）。
