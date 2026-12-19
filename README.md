# turing-screen 4.0.0 — 图灵智显 3.5″ USB 小屏 OpenWrt 驱动与监控

> **本项目由 DeepSeek 完成设计、实现与验证（2026-12-19）。** Designed, implemented and verified by **DeepSeek**. 第三方字体与 stb_truetype 的原有版权/许可证保留，见 [NOTICE](NOTICE) 与 [LICENSE](LICENSE)。

图灵智显 3.5 英寸屏幕（USB `1a86:5722`，480×320 RGB565，CDC-ACM）的纯用户态驱动与系统监控，含 UCI、procd、USB/tty 热插拔和 LuCI 控制页。**v4.0.0 已部署至 H69K，用户已目视确认：0° 横向、四核同屏、六个温度清楚，右上角为当前北京时间。**

![H69K v4.0.0 真实采样：0° 横向，全部 CPU 核、六个温度与北京时间](tests/router-v4/h69k-v4-final.png)

*H69K（RK3568，4 核 ARMv8，ImmortalWrt SNAPSHOT，Linux 6.18 aarch64）真实数据由 `/usr/libexec/turing-screen-ctl preview` 离屏渲染；屏幕上显示同一布局的原始帧。右侧仅多了采集时间差。*

## v4.0.0 新增

| 需求 | 已实现 |
|---|---|
| 四向旋转，设置页可调，预览可查看 | LuCI「屏幕方向（安装转角）」：`0° / 90° / 180° / 270°`；UCI `rotation`，CLI `--rotation`。保存由 procd 重启自己的守护、持久生效；预览 PNG 与页面图像按真实逻辑尺寸显示。 |
| 90°/270° 真正适合竖屏 | 不是把横图硬缩：画布 320×480，重新排版的竖屏界面——两行表头、全部核心模板、2 列温度网格、纵向内存/磁盘、底部高网卡卡。 |
| 180° 倒置 | 480×320 逻辑画布重新绘制，原始面板帧倒转 180°；预览仍正向可读。 |
| 时间跟随 OpenWrt，无需时区文字 | 直接使用 NTP 校准的实时钟 `time(NULL)`；每次画表头读取 `/etc/TZ`（或测试用的 `TS_TZ_FILE`），`setenv(TZ)+tzset()` 后 `localtime()`，`%H:%M:%S`。H69K `/etc/TZ=CST-8`，界面 14:26:43 与路由器 CST+0800 一致；无 `UTC+8` 等后缀。 |

保留 v2/v3 全部显示能力：CPU 每核占用+频率，按核数选模板且**全部核心同屏、无轮换**；每核仅一根按负载着色的比例条（原始值 `<40` 绿、`40≤x<80` 黄、`x≥80` 红）；1–6 温度自动排版；内存/磁盘柱条；可选网口 RX/TX 速率；增量脏矩形刷新、实测刷新下限、半周期错相；USB 热插拔按需启停；线程展示已删除。

### 四向预览（六温度，合成夹具）

| 0° · 480×320 | 90° · 320×480 |
|---|---|
| ![0度](tests/output-v4-final/rot-0.png) | ![90度](tests/output-v4-final/rot-90.png) |
| **180° · 480×320** | **270° · 320×480** |
| ![180度](tests/output-v4-final/rot-180.png) | ![270度](tests/output-v4-final/rot-270.png) |

逻辑图都是供人正向阅读的；实际送往 480×320 控制器的是旋转后的 raw 帧（另存 `-raw.png`）。`rotation` 表示屏体顺时针安装转角；90° 的 raw 为逻辑图逆时针 90°，270° 为顺时针 90°，180° 为倒转。协议 opcode 121/122/110/197 与初始化没有改动。软件变换在最终 RGB565 raw 上完成，所以普通 USB 显示无需修改控制器方向/分辨率寄存器。

### 原生竖屏：1–8 核与温度自动布局

- CPU：1 核单行宽格、2 核单列两行、3–4 核 2×2、5–6 核 2×3、7–8 核 2×4；每核仍有占用百分数、频率数字、单根比例彩条。>8 核沿用紧凑全核回退网格。
- 温度：1 个 hero 大字、2 个并排大字、3–4 个 2 列网格、5–6 个 2 列×3 行；奇数末项居中。最多 6 源；超过时保留前 6 并告警，无效跳过，全无效回退 auto。
- 内存/磁盘并排，网卡在底部用高卡大字 RX/TX；隐藏内存或磁盘时网卡占用剩余空间。温度或状态卡关闭/缺失都有安全回退。

| 8 核 + 六温，全部卡片 | 5 温自动布局 |
|---|---|
| ![8核竖屏](tests/output-v4-final/portrait-core8.png) | ![5温竖屏](tests/output-v4-final/portrait-temp5.png) |

更多见 [docs/release-4.0.0.md](docs/release-4.0.0.md) 与最终回归 [tests/output-v4-final/assertions.txt](tests/output-v4-final/assertions.txt)。

## H69K 已部署状态

- 设备 `192.168.2.1`，ImmortalWrt SNAPSHOT r0-fe797761，RAM 4 GB，RK3568 4 核 ARMv8 aarch64；USB `1a86:5722` → `cdc_acm` → `/dev/ttyACM0`（其他 `0e8d:7127` 的 ttyUSB0…6 不会误配）。
- 版本 `turing-screen 4.0.0`；`/usr/bin/turing-screen` SHA-256 `a6cd97203d595c7bfd4b8214a10faaba58cb41806325d570c670cf48951ffe7b`，`/www/luci-static/resources/view/turing-screen/control.js` SHA-256 `33173cae5f7f5f4ede87aaaf21fc943bcb822e86c1f0e1ec380266db409697d5`，安装后 `/etc/config/turing-screen` SHA-256 `c771cbfc0acd0b7dcf9f65c927c40827280aac9e7f0e6f8c87e7f49f44f70983`。
- 配置：`enabled=1 port=auto iface=br-lan brightness=80 interval=0.5 delta=1 show_memory=1 show_disk=1 disk=auto rotation=0 invert=0 mirror=0`；`temp_source` 顺序为 `hwmon0/temp1_input,hwmon1/temp1_input,hwmon3/temp1_input,hwmon4/temp1_input,thermal_zone0,thermal_zone1` → 短名 CPU / GPU / WiFi 0 / WiFi 1 / CPU TZ / GPU TZ。
- 用户目视确认后：PID `6870`，fd `3 → /dev/ttyACM0`，2 线程，RSS 约 5.0 MB；采样时累计 `frames=178`，, steady_samples=32, avg_refresh_ms=140.237, min=74.204, max=215.956, full_avg=1780.648, interval=500, offset=250`。这些数字是运行快照，会随负载更新。
- 通过真实 Edge 浏览器登录 H69K LuCI：依次选 90°→保存应用→新 PID 5379；180°→PID 5849；270°→PID 6394；最后 0°→PID 6870。每次 reload 后 selection、badge、自然图像尺寸都保持（90/270 为 320×480 且竖屏样式，0/180 为 480×320），无 JS 错误，六温/iface/interval/brightness/delta/show_memory/show_disk 全部保留。证据 [tests/router-v4/luci-e2e.txt](tests/router-v4/luci-e2e.txt)。
- 升级前 v3.0.0 已备份于 H69K `/root/ts-v4.0.0-backup/`（二进制、config、ctl、init、两个 hotplug、LuCI JS）；更早 `/root/ts-v3.0.0-backup/`、v2、v1 备份保留。

![v4.0.0 真实 LuCI：0°、六温度、实时实测刷新下限](tests/router-v4/luci-v4-release-final.png)

## 旋转实现细节

| `rotation`（屏体顺时针安装） | 逻辑画布/排版 | 发往 480×320 面板的 raw 变换 |
|---|---|---|
| `0` | 480×320，v3 横向模板 | 与逻辑图相同 |
| `90` | 320×480 原生竖屏 | 逻辑图逆时针旋转 90°，看物理屏时正向 |
| `180` | 480×320 横向重绘 | 逻辑图旋转 180° |
| `270` | 320×480 原生竖屏 | 逻辑图顺时针旋转 90°，看物理屏时正向 |

- `ts_view_dimensions(rotation,w,h)` 决定逻辑画布；`ts_render_view(fb,s,cfg,t,now,w,h)` 选择横向/竖屏排版；`ts_rotate_to_panel(dst,fb,w,h,rot)` 产生固定 480×320 的 raw 帧。
- 第一帧发送 raw 整屏；之后 `ts_diff_rects` / `ts_screen_send_diff` 在 raw 面板坐标系比较相邻帧，矩形合并、大小端适配与屏幕协议不变。
- 时钟：`sync_router_tz()` 在每次 `draw_header` 执行。POSIX 读 `TS_TZ_FILE`（测试覆盖接口）或 `/etc/TZ` 去除换行后 `setenv("TZ",...); tzset()`；Windows 使用 `_putenv_s`/`_tzset` 供本机预览。`time(NULL)` 直接取自经过 NTP 校准的内核时间，不维护独立偏移或手动时区表。
- 时间无时区文字；`rotation` 只影响软件显示，不改路由器系统时区、NTP、网卡等无关配置。`invert`/`mirror` 仍为厂商硬件镜像/扫描方向修补，默认 0，独立于新 `rotation`。

## 功能与 UCI

| 项目 | 行为 |
|---|---|
| CPU | 每核使用率/频率，2/4/6/8 专用密度模板，全部逻辑核一屏；采集上限 64；不分页/不轮换。>8 核紧凑网格。 |
| 温度 | `--list-temps` 枚举 hwmon + thermal_zone（短名区分 TZ）；最多同时 6 源，按顺序；UCI comma 或 list；LuCI 多选；缺失/无效/全无安全回退。 |
| 网络 | `--list-ifaces` 枚举；`--list-ifaces` 的 auto 是启发式，生产推荐显式 `br-lan`；显示 RX/TX、链路 Mbps/up。H69K 可选 eth1 LAN、eth3 4G 上行或 WLAN。 |
| 内存/磁盘 | `show_memory` / `show_disk` 开关；`--list-disks` 枚举可写文件系统，`disk=auto` 优先 `/overlay`，跳过只读/伪文件系统。无可用源安全显示 `--`；卡片隐藏时 JSON 仍采集。 |
| 刷新 | `delta=1` 首帧整屏后只发送变化矩形；最近 32 个稳态发送样本（渲染+发送）用于 `/tmp/turing-screen-refresh.json` 的真实下限，整屏模式采用整屏平均；送屏 tick `kT`，采样 tick `(k+0.5)T`，滞后跳拍不补发。 |
| 电源/背光/朝向 | `brightness 0–100%` 映射原厂 0–255；`invert/mirror` 硬件修补；`rotation` 软件四向，默认0。 |
| 热插拔 | 只认 `1a86:5722`；有屏才启动 procd 守护，无屏不驻留；tty/usb hotplug 管理自己的服务。 |
| LuCI | 服务 → 图灵智显屏幕：实时干跑预览、USB/PID/版本、启停、方向、亮度、刷新间隔（动态实测下限）、网口、1–6 温复选、内存/磁盘/磁盘选择、高级端口/翻转/镜像/delta。保存一次重启自己的服务。 |

### UCI 选项 `/etc/config/turing-screen`

| 选项 | 默认 | 说明 |
|---|---|---|
| `enabled` | `1` | 0 禁用并释放串口。 |
| `port` | `auto` | 严格按 1a86:5722 选择 tty；可固定 `/dev/ttyACM0`。 |
| `iface` | `auto` | `--list-ifaces` 的名称；H69K 设为 `br-lan`。 |
| `temp_source` | `auto` | 最多6个 id，逗号或 UCI list；H69K 为六源。 |
| `brightness` | `80` | 0–100。 |
| `interval` | `2` | 目标周期秒，有限正数；H69K 0.5；LuCI 根据实测下限校验。 |
| `show_memory` / `show_disk` | `1` / `1` | 内存/磁盘卡。 |
| `disk` | `auto` | `--list-disks` 挂载点；H69K `/overlay`。 |
| `invert` / `mirror` | `0` | 厂商硬件反转/镜像修补。 |
| `rotation` | `0` | **v4 新增**：屏幕顺时针安装转角 `0/90/180/270`。非法 UCI 值告警回退0；非法 CLI exit2。 |
| `delta` | `1` | 1=变化矩形，0=每帧整屏。 |

`show_threads`、`top_n` 已废弃、读取时告警忽略，LuCI 保存时移除；没有 `--cpu-first`、`--top`、`--show-threads`。

```sh
# 枚举 / 本地预览（不打开或写串口）
/usr/bin/turing-screen --list-temps
/usr/bin/turing-screen --list-ifaces
/usr/bin/turing-screen --list-disks
/usr/bin/turing-screen --once --json --preview /tmp/preview.png --rotation 90
/usr/bin/turing-screen --once --json --preview /tmp/view.png --preview-raw /tmp/raw.png --rotation 270

# 正常调整只用 LuCI 或 UCI 的 rotation 字段；不要在 daemon 运行时再开 --send
uci set turing-screen.main.rotation='90'
uci commit turing-screen
/etc/init.d/turing-screen reload
logread | grep turing-screen
```

## 安装与构建

### A. OpenWrt / ImmortalWrt feed（源码）

仓库根是 feed：`package/turing-screen/Makefile` 从源码编译，安装二进制、UCI 默认配置、init/hotplug、`turing-screen-ctl`、LuCI JS/menu/ACL 和字体许可。依赖 `kmod-usb-acm` 与 `luci-base`。公开 feed：<https://github.com/zhou1407/turing-screen-feed>。

```sh
# 在你的 OpenWrt/ImmortalWrt 源码树；路径换为实际 checkout
echo 'src-link turing-screen /absolute/path/to/turing-screen-feed' >> feeds.conf
./scripts/feeds update turing-screen && ./scripts/feeds install turing-screen
make menuconfig   # Utilities -> turing-screen M/*；LuCI 依赖
make package/turing-screen/compile V=s
```

预编译产物是 Zig musl 静态 ELF；本轮仍未实际执行完整 OpenWrt SDK/buildroot 打包。H69K 是用 aarch64 静态产物与仓库文件安装。生成 `.apk`/`.ipk` 的路径随分支而异。

### B. 预编译归档

`dist/turing-screen-4.0.0.tar.gz`（仓库外层的完整交付归档；feed checkout 内也随源发布）含五个 Linux musl 静态目标（x86_64、aarch64、armv7hf、mipsel、mips 大端）、Windows 验证 exe、源码/许可/文档、夹具/测试证据/pyc 测试脚本。目标只需 `cdc_acm` 和 `luci-base`，无 Windows/.NET 运行依赖。

```sh
cd /tmp && tar -xzf turing-screen-4.0.0.tar.gz && cd turing-screen-4.0.0
PKG=package/turing-screen; BIN=bin/aarch64-linux-musl/turing-screen
# 更新已有安装先备份 /usr/bin/turing-screen、/etc/config/turing-screen、LuCI JS
cp $BIN /usr/bin/turing-screen
cp $PKG/files/turing-screen-ctl /usr/libexec/turing-screen-ctl
cp $PKG/files/turing-screen.init /etc/init.d/turing-screen
cp $PKG/files/turing-screen.config /etc/config/turing-screen   # 仅新装；升级保留旧定制
cp $PKG/files/turing-screen.hotplug /etc/hotplug.d/tty/20-turing-screen
cp $PKG/files/turing-screen.hotplug /etc/hotplug.d/usb/20-turing-screen
cp $PKG/files/luci/luci-app-turing-screen.menu.json /usr/share/luci/menu.d/luci-app-turing-screen.json
cp $PKG/files/luci/luci-app-turing-screen.acl.json /usr/share/rpcd/acl.d/luci-app-turing-screen.json
cp $PKG/files/luci/turing-screen-control.js /www/luci-static/resources/view/turing-screen/control.js
cp $PKG/files/licenses/*.txt /usr/share/turing-screen/licenses/
chmod 755 /usr/bin/turing-screen /usr/libexec/turing-screen-ctl /etc/init.d/turing-screen /etc/hotplug.d/*/20-turing-screen
/etc/init.d/rpcd reload; /etc/init.d/turing-screen enable; /etc/init.d/turing-screen restart
# 从旧版升级只需更新程序和 JS，并 `uci set turing-screen.main.rotation='0'` / commit / reload
```

### C. 本机编译

```sh
make native                       # 宿主 Linux，build/native/turing-screen
make win ZIG=/path/to/zig.exe     # 需 Zig；build/win/turing-screen.exe 供测试
```

根 Makefile 自动识别 `openwrt/package/.../src` 或 feed checkout 的 `package/.../src`；Linux 链接 `-pthread -lm`。Windows 仅测试用。

## CLI 与 JSON

`--config FILE`、`--root DIR`、`--once`、`--preview OUT.png`（逻辑正向视图，宽480或320）、`--preview-raw OUT.png`（实际480×320 raw）、`--send`、`--json`、`--rotation DEG`、`--iface NAME`、`--temp-source IDS`、`--disk MOUNT`、`--brightness N`、`--interval SEC`、`--show-memory 0|1`、`--show-disk 0|1`、`--delta 0|1`、`--stats-file FILE`、`--list-temps|--list-ifaces|--list-disks`、`--find-panel`、`--wait-panel MS`、`--invert/--mirror`、`-h/-V`。`--preview` 且无 `--send` 是离屏干跑，不打开串口；`--once --send` 会真实写屏，先停守护。

JSON 顶层：`hostname`, `uptime_sec`, `rotation`, `view_width`, `view_height`, `cpu{ncpu,shown,avg_usage,cores[{usage,freq_mhz}]}`, `net{iface,present,rx_bps,tx_bps,link_mbps,up}`, `temp{...}`（第一项兼容）, `temps[{valid,id,short_label,label,temp_c}]`（最多6项按选序）, `mem{...}`, `disk{valid,mount,source,fstype,total_kb,available_kb,used_kb,used_pct}`。无 `threads`、`page_first`；`cores` 始终完整。`view_width/height` 为逻辑预览尺寸，屏幕 raw 始终480×320。

`/tmp/turing-screen-refresh.json` 包含运行中 PID、interval_ms、offset_ms=半周期、frames、steady_samples、avg/min/max/last_refresh_ms、full_frames、avg_full_refresh_ms、measured；仅成功发送后更新，ctl 只信任 PID 匹配的当前进程。调试 `TS_TRACE_FRAMES=1`。

## 验证、发布与限制

- 最终本地回归 `tests/output-v4-final/assertions.txt`：**74 PASS / 0 FAIL**，覆盖四角度逻辑/raw 尺寸、rotation JSON、1/2/4/6/8 核竖屏、六温与1–5温自动排版、内存/磁盘/网卡开关、TZ、UCI/CLI 合法/非法回退、PNG 尺寸及哈希。阈值单条像素测试 **42 PASS**；脏矩形测试（300轮随机性质 + 真实渲染帧）通过；Pillow 四角度 raw 逆变换四者 **mismatch=0**；固定 epoch TZ 测试 CST-8/UTC/EST冬令时/同进程切回 **4 PASS**。测试是合成夹具或直接快照，不是实物像素抓取。
- 最终产物与 SHA-256 详见 [docs/release-4.0.0.md](docs/release-4.0.0.md)；Windows exe `b7a654bf…a52f54`，aarch64 部署二进制 `a6cd9720…1ffe7b`。所有目标 `-Wall -Wextra` 构建 exit0、warnings 0；Linux ELF 均 ET_EXEC 静态 musl、无 PT_INTERP/PT_DYNAMIC。
- H69K 真实 LuCI 保存/重载四角度全部通过；真机 staged 只读预览四角度时间与路由器 `date`/`ubus system info` 的 CST+0800 一致；用户目视确认最终 0°：**「正常：0°横向，四核同屏、六温度清楚，右上时间是当前北京时间（不再显示 UTC）」**。90/180/270 的中间变化由真实 LuCI/预览/进程重启验证，未另行要求用户在每个侧置角度肉眼确认。
- 屏幕 90/270 的竖屏布局为逻辑正向 320×480 预览，raw 侧转后送面板；物理屏未旋转摆放，未用相机逐像素比较实物。若实际安装角度不同，在 LuCI 选择对应顺时针安装转角即可。
- 最终已测核数：横向与竖屏 1/2/4/6/8（竖屏并含1–5温度、内存/磁盘开关压力项）；3/5/7 等由相邻模板自动处理，未逐一作为验收对象；>8 核尚未正式验收其紧凑回退。H69K 实际4核。
- 其它路由器需 `cdc_acm` 并自测；未跑完整 SDK 打包、未做物理拔线/断电测试、未抓取厂商协议或回读屏帧。刷新下限随负载自适应，首帧整屏约1.78 s，稳态约0.1–0.2 s，0.5 s 是目标周期，滞后不积压。

## 目录

```text
openwrt/package/turing-screen/  正式 v4.0.0 OpenWrt包: Makefile/src/files/licenses
docs/release-4.0.0.md           v4正式改动、测试、部署、回退
docs/preview-v4.md              已采用的预览阶段设计/冻结证据
docs/release-3.0.0.md           分核模板/单条压力色条/六温度（历史）
docs/protocol.md                图灵屏 USB/串口/帧与矩形协议
docs/router-h69k.md, verification.md, openwrt.md  早期实机/验证/构建记录
build/v4-build-summary.json, v4-elf-check.txt, v4-win-build.log  最终构建
tests/output-v4-final/          最终PNG/JSON/断言/阈值/时区/旋转像素证据
tests/router-v4/                H69K 部署、真实 LuCI 四向保存截图、真机预览
tests/fixture_feed.mjs          合成 /proc+/sys（1–64核、FIXTURE_USAGE、6温、5文件系统）
tests/test_thresholds.c, test_delta.c, test_tz.c, test_rotation_pixels_v4.py
```

## 许可与署名

MIT（见 [LICENSE](LICENSE)）与第三方保留声明（[NOTICE](NOTICE)）；stb_truetype 为 public domain/MIT，Rajdhani 与 JetBrains Mono 为 SIL OFL 1.1，许可证随包。**由 DeepSeek 完成。**
