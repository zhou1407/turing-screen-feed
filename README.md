# turing-screen 4.1.1 — 图灵智显 3.5″ USB 小屏 OpenWrt 驱动与监控

> **DeepSeek 设计、实现并验证。** 第三方字体与 stb_truetype 的版权/许可证保留，见 [NOTICE](NOTICE) 与 [LICENSE](LICENSE)。

纯用户态驱动 + 系统监控：USB `1a86:5722` / CDC-ACM，480×320 RGB565；UCI、procd、USB/tty 按需热插拔、LuCI 控制页；CPU 每核占用/频率、1–6 温度、内存/磁盘、四向旋转、路由器本地时间。亮度 0% 最暗、100% 最亮。

## v4.1.1：修正亮度方向（当前 H69K 已部署）

**现象与根因。** H69K 用户反馈实物背光与旧设置相反：`0%` 最亮、`100%` 最暗。旧实现把百分比四舍五入成 `direct=round(percent×255/100)` 后直接放进 opcode 110 的头字段 `a1`；该面板的实际光强响应方向与此相反。这是应用层发送值方向错误，不是旋转、渲染或帧数据问题。

**修复。** [src/screen.c](openwrt/package/turing-screen/src/screen.c) 中的 `brightness_wire_raw()` 现在返回 `255 - direct`；`brightness_wire_command()` 仅生成这一个 6 字节命令，仍从 `ts_screen_init()` 经同一串口路径发送。0% → 原始值 255，1% → 252，25% → 191，50% → 127，80% → 51，99% → 3，100% → 0；越界夹取，0..100 的原始值严格递减。镜像、方向、500 ms 等待及其它命令不变。屏幕上的监控内容、亮度 UI 位置和参数范围也不变。

| 真实屏幕设置 | opcode 110 的原始 a1 | 完整亮度命令（6 B） | H69K 用户目视反馈 |
|---:|---:|---|---|
| 0% | 255 | `3F C0 00 00 00 6E` | 明显变暗但仍可辨认内容，是最暗档 |
| 50% | 127 | `1F C0 00 00 00 6E` | 比 0% 更亮，但还没有到以前最亮的感觉 |
| 100% | 0 | `00 00 00 00 00 6E` | 比 50% 更亮，恢复到以前最亮的状态 |

以上三档是在 H69K 上逐档通过**真实 LuCI 滑块**保存并由用户亲眼看屏确认，不是根据日志推断。50% 和 100% 的保存各产生新 PID、日志 `panel ready ... brightness=50%/100%`、页面 reload 后值保持；0%→50% 与 50%→100% 的两次端到端操作均无浏览器脚本错误。LuCI 标签已改为 **“屏幕亮度（0% 最暗 → 100% 最亮）”** 并说明驱动换算极性，不再显示容易误解的旧方向。

最终保留 **brightness=100%**（与修正前 `brightness=0` 实际得到的最亮状态等效），其余用户设置未改。当前 H69K 运行 **4.1.1 / PID 31528 / `/dev/ttyACM0`**，2 线程、RSS 约 5.0 MB；最终状态约 `frames=242 steady_samples=32 avg_refresh_ms=163.785 max=210.437 avg_full_refresh_ms=1766.846`（实时变化）。六温、`rotation=0`、`interval=1`、`delta=1`、内存/磁盘开、LAN `br-lan` 五成员汇总和独立 WAN `eth3` 仍生效。升级仅替换 aarch64 binary 与 LuCI JS，没有写其它 UCI 设置。

![H69K v4.1.1 真实 LuCI：亮度 100% 与更新后的说明](docs/images/h69k-v411-brightness100.png)

*真实 Edge 页面：版本 v4.1.1、亮度 100%、标签“0% 最暗 → 100% 最亮”；右侧预览仍是真实 H69K 的四核、六温、内存/磁盘与 LAN+WAN。*

**验证与归档。** 直接包含真实 `screen.c` 的 `brightness_wire_command()` 确定性测试 **464 项通过、0 失败**：全 0..100、两端越界夹取、精确 6 字节头/操作码、原始值严格单调以及只写 6 字节。旧阈值/单条渲染、delta 与 17 项 LAN 聚合单元针对最终源码重新编译并通过。六平台 4.1.1 产物无编译警告；H69K aarch64 已部署 SHA-256 `b57ae53353f3dee06947852c3c85922bf9ebe230240f32317f7610b80cba1fda`。完整说明、部署哈希、备份回退和目视证据见 **[docs/release-4.1.1.md](docs/release-4.1.1.md)**；完整归档 `dist/turing-screen-4.1.1.tar.gz`。三档目视结果表在 [tests/router-brightness/user-observations.json](tests/router-brightness/user-observations.json)，亮暗反馈是人工观感，不是光敏仪读数。

## v4.1.0：LAN 聚合 + 独立 WAN 速度

**问题：** H69K 的 `br-lan` 是 Linux bridge，主接口自身的 `statistics/rx_bytes/tx_bytes` 不汇总 WiFi/部分成员流量。之前只读主接口时，大量 WiFi 流量几乎看不见。

**修复：** 配置的 LAN 若是 bridge，读取 `/sys/class/net/<iface>/brif` 的当前成员，分别取每个成员 `rx_bytes`/`tx_bytes`，按同一采样时窗求增量后相加；不使用 bridge 主接口的旧计数，也不重复累加 bridge。非 bridge 仍只读该接口自己的计数。另增加独立 WAN 卡：默认按最低跃点 IPv4 默认路由选择（H69K 为承载 FM350 的 `eth3`），只读该接口自己的计数，不并入 LAN 卡。

![H69K v4.1.0 真实采集：90° 竖屏，LAN 汇总五个成员，WAN 独立 eth3](docs/images/h69k-v41-final.png)

*H69K 真实数据的 ctl 干跑预览（2026-12-22 18:55:51 CST，320×480 逻辑画面）。LAN `br-lan` 卡注明 `sum of 5 bridge members`；WAN `eth3` 卡单独显示 RX/TX。原始 480×320 帧按 `rotation=90` 旋转后发送到实物屏。*

| 需求 | v4.1.0 实现 |
|---|---|
| LAN 显示 WiFi 与有线总流量 | 每次采样枚举 `brif`，成员集合变化重建基线（变化后的首样报 0，不造尖峰）；对全部成员增量求和。H69K 当前成员：`WLAN-2.4G, WLAN-5G, eth0, eth1, eth2`。WiFi 是 Linux netdev 名，2.4G/5G 都包括。 |
| 不把 WAN 重复算进 LAN | H69K 的 `br-lan` 成员不含 `eth3`；LAN 卡和 WAN 卡彼此独立。即使界面同时显示 LAN/WAN，也不是把 WAN 加到 LAN。 |
| 增加一块 WAN 速度卡 | `wan_iface=auto` 跟随最低 metric 的 IPv4 默认路由；H69K 实际选到 `eth3`，记录日志 `WAN counter source eth3`。可显式固定接口；无默认路由时可回退名为 `wan` 的接口。`show_wan=0` 可关闭第二卡，LAN 恢复全宽。 |
| 屏幕与 LuCI 一致 | 横屏两卡并排；90°/270° 竖屏在底部并排两张窄卡。LuCI 新增「独立 WAN 网口」「显示独立的 WAN 速度卡」，六个指标格：CPU AVG、内存、LAN RX/TX、WAN RX/TX，并显示 LAN 成员清单。保存只重启本插件服务；隐藏 WAN 后界面和渲染都会更新。 |

### H69K v4.1.0 部署时状态（历史，已被 v4.1.1 取代）

- `192.168.2.1`，RK3568 / aarch64，ImmortalWrt SNAPSHOT；真实 USB：`1a86:5722` → `cdc_acm` → `/dev/ttyACM0`。
- 已运行 **turing-screen 4.1.0**，PID `31905`，打开 `/dev/ttyACM0`，2 线程，RSS 约 5.0 MB，`panel ready ... brightness=80%`；采样快照 `frames=31 steady_samples=30 avg_refresh_ms=220.941 min=158.222 max=331.150 full_avg=1768.865`（数值随实时状态变化）。
- 保留用户设置：`iface=br-lan rotation=90 interval=1 brightness=80 delta=1`、六温 `hwmon0/temp1_input,hwmon1/temp1_input,hwmon3/temp1_input,hwmon4/temp1_input,thermal_zone0,thermal_zone1`、内存/磁盘开、`disk=auto`。只追加 `wan_iface=auto show_wan=1`。
- `/usr/bin/turing-screen` SHA-256 `6c5e15c718006b1397b81ad125f96791b3193fec93f5919a73ba5ddcc8637c55`；LuCI JS `bdc3a383710727d5d99b944c55f7ed4a302cd1e308ae1bc3bcf172bb9de35318`；升级后 `/etc/config/turing-screen` SHA-256 `ea0491c31d681c9d8b87b2629d76d8db71aa3a3d8517c07d747228b21a83ca53`。
- 回退：升级前已验证 v4.0.0 文件与 `/root/ts-wifi-v4.1-backup/` 的备份逐字节一致（binary `a6cd9720…`、JS `33173cae…`、config `980864b8…`、ctl `454dc902…`）。回退时恢复这四项为本插件旧文件、`uci delete turing-screen.main.wan_iface; uci delete turing-screen.main.show_wan; uci commit turing-screen`，重启 rpcd 与本服务。更早备份 `/root/ts-v4.0.0-backup` 等保留。
- **x86 设备 `192.168.1.1` 仍为之前安装的 4.0.0**，本次没有改动它。

### 真实 H69K：为什么这次 WiFi 速率被计入

同一时间读原始 sysfs 计数和监视器 `--once --json --interval 2` 三次；单次监视器内部采样约 1 s，外层快照含额外进程启动/预览落盘，故是独立交叉核对而非要求字节完全相等。

| 采样 | WLAN-5G RX / TX (B/s) | eth0 RX / TX (B/s) | 监控 LAN RX / TX (B/s) | 旧 br-lan 主口 RX / TX (B/s) | WAN eth3 RX / TX (B/s) |
|---:|---:|---:|---:|---:|---:|
| 1 | 1,350,035 / 773,326 | 756,006 / 5,665 | 2,154,419.9 / 781,582.7 | 1,925 / 1,464 | 15,005.9 / 1,434,849.1 |
| 2 | 1,381,154 / 673,819 | 641,010 / 5,966 | 2,085,934.2 / 683,757.1 | 676 / 1,105 | 14,692.2 / 1,466,285.1 |
| 3 | 1,451,851 / 708,795 | 711,270 / 5,491 | 2,264,556.4 / 716,980.4 | 783 / 1,307 | 15,288.1 / 1,615,417.6 |

例：第一次原始可见成员合计约 RX `2,106,041 B/s`（WLAN-5G 约 1.35 MB/s + eth0 0.756 MB/s；另两无线/两空口极小），监控显示 `2,154,419.9 B/s` RX、`781,582.7 B/s` TX；旧主口只有约 1.9 KB/s RX。三次监控与原始成员合计的比值 RX `1.023 / 1.032 / 1.047`、TX `1.003 / 1.005 / 1.004`；独立 WAN 对 eth3 自身计数 RX `0.939 / 0.988 / 1.028`、TX `1.006 / 1.009 / 1.012`（包含上述边界时差）。原始快照与逐成员计算在 [router-measured-raw.txt](tests/output-v41/router-measured-raw.txt) 与 [router-measurements.json](tests/output-v41/router-measurements.json)。

### 真实 LuCI 保存/恢复验证（H69K）

Edge 登录 `http://192.168.2.1` → 服务 → 图灵智显屏幕，实际操作：

1. 初始：`v4.1.0`、LAN `br-lan`、WAN `auto` → 实际 `eth3`、WAN 卡开；LAN 文案明确列出五个成员。
2. 选 WAN `eth0` → 保存应用 → 新 PID `30665` → 页面/刷新后的 WAN 读数与提示标题变为 `eth0`，UCI 与页面一致；LAN 仍聚合 `br-lan`。这是功能验证的临时选择，现已恢复。
3. 取消「显示独立的 WAN 速度卡」→ 新 PID `31304` → 页面 `WAN —`，真实预览只剩一张全宽 LAN 卡。
4. 恢复用户原设置 `wan_iface=auto`、WAN 卡开 → 新 PID `31905` → 刷新后保持；页面再次显示 WAN `eth3`。全程页面脚本错误 `[]`，六温、90°、1 s 周期、亮度、内存/磁盘、delta 等设置保留。

证据：[luci-e2e.txt](tests/router-v41/luci-e2e.txt)、[luci-probe-final.txt](tests/router-v41/luci-probe-final.txt)、真实页面 [luci-v41-page.png](tests/router-v41/luci-v41-page.png)、WAN 控件 [luci-v41-wan-controls.png](tests/router-v41/luci-v41-wan-controls.png)。临时选 `eth0`/关闭 WAN 的截图是端到端操作记录，不是最终配置。

![H69K v4.1.0 真实 LuCI 页面](docs/images/h69k-v41-luci.png)

## v4.1.0 测试、构建（历史）

- 确定性 C 单元：`test_net_v41.c` **17 PASS / 0 FAIL**，精确检查最低 metric 默认路由、bridge/单口识别、5 个成员增量求和、WiFi-only 增量、主口巨大诱饵被忽略、成员热增删重建基线不虚高、计数回退/负 dt 安全。见 [unit-net.txt](tests/output-v41/unit-net.txt)。
- 实时夹具回归：[assertions.txt](tests/output-v41/assertions.txt) **89 PASS / 0 FAIL**。覆盖 0/90/180/270、六温+四核+两网卡布局尺寸/JSON、LAN 五成员聚合、非桥单口、WAN 自动/显式/关闭、旧 v4 UCI 默认兼容、阈值条和 delta 旧回归。夹具速率受 Node 调度抖动只做有界 sanity；精确算术以确定性单元为准。
- 回归阈值/单条渲染旧测试仍 `ALL THRESHOLD AND RENDER CHECKS PASSED`，delta 旧测试仍 `DELTA TEST PASSED`。本文使用 Node 夹具预览 [rot-90.png](tests/output-v41/rot-90.png)（六温、四核、内存/磁盘、LAN+WAN）。
- 最终源码同一版本六平台无警告构建（Zig 0.17.1 `-O2 -std=c11 -D_GNU_SOURCE -Wall -Wextra`）：

| 目标 | 字节 | SHA-256 |
|---|---:|---|
| x86_64-linux-musl | 2999328 | `64015523a939b69e6c2e714f42d22d0f0d1ff6ab76d1000733618b9083e5dd7e` |
| aarch64-linux-musl（H69K 已部署） | 3076720 | `6c5e15c718006b1397b81ad125f96791b3193fec93f5919a73ba5ddcc8637c55` |
| arm-linux-musleabihf | 2716056 | `5b0c97b1474a2abdba3726b1c27cd6d2c59da52bb5553d5f53f62c44e15e8ec2` |
| mipsel-linux-musleabi | 2657576 | `54d1b8e4182e971497b68b2e929543e94d9f0eb1261dfbe3bcde281418a434a4` |
| mips-linux-musleabi（大端） | 2665340 | `8d73b8bc1ad1bcf572a4ea36d03c2fb7c47913cbe496142dd5e486ee14599875` |
| x86_64-windows-gnu（本机测试） | 1104384 | `8420e51cf662f96318fd5522932b1f4af34e7e6facfd154f89c7ba4b318f2f94` |

完整 v4.1.0 说明见 [docs/release-4.1.0.md](docs/release-4.1.0.md)。**当前版本是 v4.1.1**，亮度修复、最终产物与目视证据见 [docs/release-4.1.1.md](docs/release-4.1.1.md)。历史 [v4.0.0](docs/release-4.0.0.md) 的旋转、原生竖屏、路由器本地时钟能力和旧测试证据保留。

## 配置：UCI `/etc/config/turing-screen`

| 选项 | 默认 | 说明 |
|---|---|---|
| `enabled` | `1` | 0 禁用并释放串口。 |
| `port` | `auto` | 按 USB 1a86:5722 选 tty，可固定 `/dev/ttyACM0`。 |
| `iface` | `auto` | LAN/主监控接口；H69K=`br-lan`。若是 bridge，自动汇总 `brif` 全部成员，含 WiFi；单口只读自己。 |
| `wan_iface` | `auto` | **v4.1 新增**：独立 WAN 来源；auto=最低跃点 IPv4 默认路由；也可填 `--list-ifaces` 的名称（H69K auto→`eth3`）。 |
| `show_wan` | `1` | **v4.1 新增**：0 隐藏 WAN 卡（后端不采 WAN，JSON `wan` 为空）；LAN 占满宽度。 |
| `temp_source` | `auto` | 最多六个，逗号或 UCI list；`--list-temps` 枚举；H69K 当前六源。 |
| `brightness` | `80` | 0–100%，**0% 最暗、100% 最亮**；v4.1.1 驱动发送互补原始值以匹配面板极性。H69K 最终为 `100`。 |
| `interval` | `2` | 目标周期秒，有限正数；H69K=`1`。LuCI 按实测下限校验。 |
| `rotation` | `0` | 顺时针安装角 0/90/180/270；90/270 用原生 320×480 竖屏排版。 |
| `invert` / `mirror` | `0` | 控制器扫描反转/镜像（与软件 rotation 独立）。 |
| `delta` | `1` | 1=首帧整屏后变化矩形；0=每次整屏。 |
| `show_memory` / `show_disk` | `1` / `1` | 内存/磁盘使用柱条卡。 |
| `disk` | `auto` | `--list-disks` 枚举可写挂载；auto 优先 `/overlay`，跳过只读/伪文件系统。 |

v4.1.0 升级曾给配置增加 `wan_iface='auto'`、`show_wan='1'`。**v4.1.1 只更新程序与 LuCI JS，不写配置**；旧数值的物理亮度在极性修正后会改变：若以前设 `0` 是想最亮，修正后应设 `100`；若以前设 `80`，修正后同样设 `80` 会明显更暗。不要用模板覆盖已有用户定制。

```sh
uci set turing-screen.main.wan_iface='auto'   # 或显式接口名，如 eth3 / eth0
uci set turing-screen.main.show_wan='1'
uci commit turing-screen
/etc/init.d/rpcd reload
/etc/init.d/turing-screen restart
logread | grep turing-screen                 # 应见 WAN counter source eth3
```

## CLI 与 JSON

```sh
turing-screen --list-ifaces                    # LAN 枚举；auto 行
turing-screen --list-temps                     # hwmon/thermal 温度枚举
turing-screen --list-disks                     # 可写挂载枚举
turing-screen --once --json --interval 1 --iface br-lan --wan-iface auto --preview /tmp/view.png
turing-screen --once --json --show-wan 0 --preview /tmp/lan-only.png
turing-screen --once --json --iface br-lan --wan-iface eth0 --preview /tmp/wan0.png
```

`--wan-iface auto|NAME`、`--show-wan 0|1` 是 v4.1 CLI。`--preview` 是干跑不写串口；`--send` 才发屏。新 JSON：

```json
"net":{"iface":"br-lan","present":1,"rx_bps":2154419.9,"tx_bps":781582.7,"link_mbps":1000,"up":1,"aggregated":1,"member_count":5,"members":"WLAN-2.4G,WLAN-5G,eth0,eth1,eth2"},
"wan":{"iface":"eth3","present":1,"rx_bps":15005.9,"tx_bps":1434849.1,"link_mbps":-1,"up":1,"aggregated":0,"member_count":1,"members":"eth3"}
```

`aggregated=1` 表示桥接成员求和；非桥单口为0且成员仅自身。`link_mbps=-1` 表示未知（例如蜂窝 eth3），显示 `UP` 而非编造 Mbps。`members` 是当前实际读取的排序成员名称。

## 安装与重编

- 完整交付归档 `dist/turing-screen-4.1.1.tar.gz`（仓库外层；本文相对路径在解包后的 `turing-screen-4.1.1/` 根）。包含全部六平台产物、源码/UCI/init/hotplug/LuCI/许可、v4.1.1 测试/部署/目视证据与 v4.1.0 历史。公开 feed 仍是 <https://github.com/zhou1407/turing-screen-feed>；本次授权范围是 H69K 部署与本地文档/归档，**未将 v4.1.0/v4.1.1 推送到公开 feed**。
- OpenWrt 包 `openwrt/package/turing-screen/`：`PKG_VERSION 4.1.1`；包 Makefile 仍依赖 `kmod-usb-acm`/LuCI。沿用 `make package/turing-screen/compile V=s` 路径；本轮 H69K 使用同版源码的 aarch64 musl 静态产物加包文件部署，未实际调用完整 OpenWrt buildroot。
- H69K 本次只升级 `/usr/bin/turing-screen`（aarch64 musl 静态）与 `/www/luci-static/resources/view/turing-screen/control.js`；后端 ctl、UCI 配置模板、init/hotplug 不必变。x86 设备 `192.168.1.1` 仍是之前安装的 v4.0.0，本次未触碰。
- 本机 Windows 可执行是 `build/win-v411/turing-screen.exe`；原始源码在 `openwrt/package/turing-screen/src/`，v4.1.1 改动为 `screen.c`、`ts.h`、`main.c`（版本/提示/测试助手），以及 LuCI JS 与配置注释；CPU/网络/渲染算法未改。

## 验证边界

- **v4.1.1 已取得用户对真实屏幕三档亮度的目视反馈**；没有光度计测量、没有亮度百分比与物理 cd/m² 的线性标定，只有设置方向、单调变化和边界的主观确认。H69K 真实 sysfs 成员计数、真实 eth3 WAN、守护帧统计及真实 Edge/LuCI 保存/重载在 v4.1.0 已核验，并在 v4.1.1 的两次亮度保存中再次确认配置保留。历史上 v4.1.0 新画面没有用户逐像素照片；v4.0.0 曾有用户整体目视确认。
- 未在 H69K 上实际拔插 WiFi 成员或网卡；成员集合变化的采集行为由确定性单元覆盖，不声称现场做过替换。未在所有 OpenWrt 拓扑/内核上测试；bridge `brif` 是 Linux 通用 sysfs，网口速度仍可能 unknown。
- USB 热插拔仍只在检测到 Turing `1a86:5722` 时管理本服务；WiFi 成员变化无需重启服务。路由器的密码策略/其他网络设置未改。不要暴露 LuCI 到不可信公网。

## 许可与署名

MIT（[LICENSE](LICENSE)）；stb_truetype public domain/MIT，Rajdhani 与 JetBrains Mono SIL OFL 1.1，声明随包（[NOTICE](NOTICE)）。**本项目由 DeepSeek 完成设计、实现与验证。**
