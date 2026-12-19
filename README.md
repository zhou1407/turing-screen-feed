# turing-screen 3.0.0 — 图灵智显 3.5″ USB 小屏 OpenWrt 驱动与监控

> **本项目由 DeepSeek 完成设计、实现与验证（2026-12-19）。** Designed, implemented and verified by **DeepSeek**. 第三方字体与 stb_truetype 的原有版权/许可证保留，见 [NOTICE](NOTICE) 与 [LICENSE](LICENSE)。

图灵智显 3.5 英寸屏幕（USB `1a86:5722`，480×320 RGB565，CDC-ACM）的纯用户态驱动与系统监控。单线程采样 + 显示线程直接经 Linux 串口驱动屏幕，无 Windows、.NET、GDI+ 或厂商服务依赖；含 UCI、procd、USB/tty 热插拔、LuCI 控制页。**v3.0.0 已部署到 H69K，用户已目视确认新画面正常。**

![H69K v3 实际采样的预览：四核分核模板、单条负载着色、六个温度来源同屏](docs/images/h69k-v3-final.png)

*H69K（RK3568，4 核 ARMv8，ImmortalWrt SNAPSHOT，Linux 6.18 aarch64）真实样本的离屏预览。屏幕实际显示由同一帧缓冲经 USB 发送。*

## v3.0.0 主要变化

- **取消 CPU 分页/轮换**：2 核用一行两个宽格；4 核用 2×2；6 核用 2 行×3 列；8 核用 2 行×4 列。每页绘制检测到的全部逻辑核，不再有 `--cpu-first`、`page_first`、4 核一页或自动换页。JSON `cores` 仍包含全部逻辑核。
- **每核只有一根比例占用条，随精确负载着色**：`x < 40` 绿 `#34d399`，`40 ≤ x < 80` 黄 `#fbbf24`，`x ≥ 80` 红 `#f87171`。条长按占用率比例，颜色按未四舍五入的原始值；例如 39.6% 显示 `40%` 但仍是绿档，79.6% 显示 `80%` 但仍是黄档。0% 只有暗底轨，无彩色填充。旧蓝色频率条/下层通栏压力条都不存在；频率只保留数字，不参与颜色。
- **最多 6 个温度来源同时显示**：1 个 hero 大字；2–4 个单行自动缩字；5 个两行（上 3 下 2 居中）；6 个两行三列，细分隔线。超过 6 个只保留请求中前 6 个有效来源并告警；无效项跳过，全无效回退 auto；无传感器显示 `--`。LuCI 可勾选 1–6 个，取消到 5 个或恢复到 6 个并保存已实测持久且立即生效。
- **保留 v2 已交付的磁盘/柱图/刷新/LuCI**：线程采集和线程卡片已删除，以可选磁盘卡片替代；CPU 占用、内存和磁盘使用率有柱条，温度与网络保留数字；增量刷新 + 实测刷新下限 + 半周期错相；按 1a86:5722 严格探测的热插拔按需启停；LuCI 控制页。

### 已交付预览（480×320）

| 2 核 | 4 核 |
|---|---|
| ![2核](docs/images/template-2-core.png) | ![4核](docs/images/template-4-core.png) |
| **6 核** | **8 核** |
| ![6核](docs/images/template-6-core.png) | ![8核](docs/images/template-8-core.png) |

夹具中 2 核为 18/92% 低/高对照，4/6/8 核为多档不同占用/频率，均为真实采集→渲染→PNG 管线；`shown == ncpu == cores.length`。8 核 100% + 2.10 GHz 也保留间距。

**同模板边界对照**：8 核快照 C0–C7 = 0/39/40/79/80/99/100/50%，唯一比例条宽度依次为 0/41/42/84/85/105/106/53 px，颜色为绿/绿/黄/黄/红/红/红/黄。下方阈值测试逐核检查了条长、颜色、含边界条件、显示舍入解耦，以及条下方区域没有任何绿/黄/红像素（无第二条色条）。

![8核阈值边界](docs/images/boundary-8-core.png)

| 温度数 | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| 预览 | ![1温](docs/images/temps-1.png) | ![2温](docs/images/temps-2.png) | ![3温](docs/images/temps-3.png) | ![4温](docs/images/temps-4.png) | ![5温](docs/images/temps-5.png) | ![6温](docs/images/temps-6.png) |

设计取舍与冻结预览阶段的完整证据见 [docs/preview-v3.md](docs/preview-v3.md)；正式变更、实测和验证边界见 [docs/release-3.0.0.md](docs/release-3.0.0.md)。

## H69K 当前部署

- 设备 `192.168.2.1`，ImmortalWrt SNAPSHOT r0-fe797761，RK3568 4 核 ARMv8 aarch64；屏幕 USB `1a86:5722` → `cdc_acm` → `/dev/ttyACM0`；4G 模块的 `ttyUSB0…6`（`0e8d:7127`）不匹配。
- v3.0.0，UCI：`enabled=1 port=auto iface=br-lan brightness=80 interval=0.5 delta=1 show_memory=1 show_disk=1 disk=auto top_n/show_threads 已不存在`。`temp_source` 为有序 6 源 `hwmon0/temp1_input,hwmon1/temp1_input,hwmon3/temp1_input,hwmon4/temp1_input,thermal_zone0,thermal_zone1`，屏幕短名为 CPU / GPU / WiFi 0 / WiFi 1 / CPU TZ / GPU TZ。
- H69K 最终稳定状态（release notes 留档）：PID 7240，`/dev/ttyACM0`，v3.0.0，用户确认后持续运行；约 4720 kB RSS、2 线程。最近 32 个稳态增量帧平均渲染+发送 122.673 ms（min 63.645、max 155.244 ms），首帧整屏 1779.657 ms；页面实测下限随之为 0.123–0.136 s，实际设置 0.5 s 周期。
- 升级前 v2.0.0 已备份在设备 `/root/ts-v3.0.0-backup/`（二进制、配置、ctl、init、两个 hotplug、JS、ACL）。正式安装的 v3 二进制 SHA-256 `c79a0bfa…18309`，见下方完整表。

![正式版 LuCI 页面：六温度已选、实测下限和实时预览](docs/images/luci-v3-final.png)

## 功能与配置

| 项目 | 行为 |
|---|---|
| CPU | 每核使用率、频率；2/4/6/8 专用模板；上限采集 64 逻辑核。其它核数自动归入相邻模板（如 3 核走 2×2、5 核走 3×2），>8 核为紧凑全核网格（兼容回退，未作为本轮 2/4/6/8 验收对象）；不分页。 |
| 温度 | `--list-temps` 枚举 hwmon 与 thermal_zone；最多同时 6 个，1–6 自动排版；UCI `option temp_source 'id1,id2'` 或 `list temp_source`；LuCI 可多选；超限/无效/全无均安全处理。 |
| 网络 | `--list-ifaces` 枚举；可自动或显式选网口（LAN/WAN/无线/4G 上行）。显示 RX/TX 实时速率、链路 Mbps、up/down。H69K 的 auto 可能选 `WLAN-5G`，实际显式 `br-lan`；也可选 `eth1` LAN 或 `eth3` 4G。 |
| 内存 | 可选卡片，已用百分比/已用/总量、紫色使用率柱条。隐藏仅影响屏幕，JSON 仍采集。 |
| 存储 | 用磁盘替代 v1 线程展示；`--list-disks` 枚举可写文件系统；`disk=auto` 偏重可写持久 `/overlay`（H69K f2fs），跳过 /rom、tmpfs 等。绿色/黄色使用率柱条、已用/总量/fstype。可 `show_disk=0` 关闭。无可用文件系统时安全显示 `--`。 |
| LuCI | 服务 → 图灵智显屏幕：实时干跑预览、服务状态 USB/PID/version、启停、亮度、刷新间隔、网口、多温勾选、磁盘/内存卡片、朝向/串口/增量开关。保存经 uci.save/apply 由 procd 重启一次。 |
| 刷新 | 首帧整屏；后续按 16×8 脏块合并矩形只发变化像素。最近 32 个稳态帧实测（渲染+发送）写入 `/tmp/turing-screen-refresh.json`，UI 按 delta 开/关分别用稳态/整屏均值下限拒绝过小输入。送屏 tick `kT`、采样 tick `(k+0.5)T`。 |
| USB 热插拔 | 仅严格探测 1a86:5722 的 tty 存在才启动 procd 实例；无屏时不驻留、不占串口。tty/usb add/remove 事件启停自己的服务。 |

### UCI 选项（`/etc/config/turing-screen`）

| 选项 | 默认 | 说明 |
|---|---|---|
| `enabled` | `1` | 0 禁用并释放串口。 |
| `port` | `auto` | 严格按 1a86:5722 查 tty；也可固定 `/dev/ttyACM0`。 |
| `iface` | `auto` 或部署设为 `br-lan` | `--list-ifaces` 名称；生产建议显式。 |
| `temp_source` | `auto`（部署为六源） | 1–6 个 id，逗号分隔或 UCI list；无效安全回退。 |
| `brightness` | `80` | 0–100%，映射原厂 0–255 背光寄存器。 |
| `interval` | `2`（H69K 0.5） | 目标刷新/采样周期秒，有限正数；LuCI 按实测动态下限校验，无固定上限。 |
| `show_memory` / `show_disk` | `1` / `1` | 两张可选状态卡。 |
| `disk` | `auto` | `--list-disks` 挂载点；H69K 实际 `/overlay`。 |
| `invert` / `mirror` | `0` | 厂商反向扫描/镜像修补。 |
| `delta` | `1` | 开：首帧后变化矩形；关：每帧整屏。 |

`top_n`、`show_threads` 已废弃：旧配置若仍含有它们会告警并忽略，从 LuCI 保存会移除旧键。`--temp-source` 示例（H69K 六源）：

```sh
/usr/bin/turing-screen --list-temps       # 枚举当前来源/读数/短名
/usr/bin/turing-screen --list-ifaces       # 枚举网口、状态、链路、auto
/usr/bin/turing-screen --list-disks        # 枚举可写文件系统及用量
uci set turing-screen.main.temp_source='hwmon0/temp1_input,hwmon1/temp1_input,hwmon3/temp1_input,hwmon4/temp1_input,thermal_zone0,thermal_zone1'
uci set turing-screen.main.disk='auto'; uci commit turing-screen
/etc/init.d/turing-screen reload
logread | grep turing-screen
```

也可在 LuCI 中全部用界面操作。`--temp-source` 也可以写 UCI `list temp_source 'hwmon0/temp1_input'` 多行；顺序就是屏幕/JSON 顺序。

## 安装与构建

### A. OpenWrt/ImmortalWrt feed（源码）

仓库根就是 feed：`package/turing-screen/Makefile` 直接编译源码/安装文件，不下载预编译物。

```sh
# 在你的 OpenWrt / ImmortalWrt 源码树中；路径换成实际 checkout
echo 'src-link turing-screen /absolute/path/to/turing-screen-feed' >> feeds.conf
./scripts/feeds update turing-screen && ./scripts/feeds install turing-screen
make menuconfig   # Utilities -> turing-screen（M 或 *）及 LuCI；依赖 kmod-usb-acm + luci-base
make package/turing-screen/compile V=s
```

也可复制 `package/turing-screen` 到 buildroot `package/`。生成 `.apk`/`.ipk` 的路径随分支而异。源码已用 Zig 0.17.1 对五个 Linux musl 目标和 Windows 实际编译为静态产物；**本轮没有跑完整 OpenWrt SDK/buildroot 的包编译**，H69K 是用同一份 aarch64 静态产物和包内文件安装；全新 SDK 构建请保留 `V=s` 日志。

### B. 预编译静态二进制（H69K/aarch64 等）

发布归档 [dist/turing-screen-3.0.0.tar.gz](dist/turing-screen-3.0.0.tar.gz) 含五架构 musl 静态 ELF、Windows 测试 exe、完整包源文件、许可、文档、夹具/测试数据。目标需内核 `cdc_acm`（通常 `kmod-usb-acm`）和 `luci-base`。

```sh
# 从归档解出后（假设已放到 /tmp），在 aarch64 设备上：
cd /tmp && tar -xzf turing-screen-3.0.0.tar.gz && cd turing-screen-3.0.0
PKG=package/turing-screen; BIN=bin/aarch64-linux-musl/turing-screen
# 已有定制先备份 /etc/config/turing-screen、/usr/bin/turing-screen 与 LuCI JS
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
/etc/init.d/rpcd reload   # 刷新 ACL；必要时强刷 LuCI 页
/etc/init.d/turing-screen enable && /etc/init.d/turing-screen start
```

覆盖默认配置会丢失已有网口/温度等定制；升级 H69K 时应保留现有 UCI，仅更新程序/LuCI 并按需增加温度项。当前 H69K 的升级/回退见 [docs/release-3.0.0.md](docs/release-3.0.0.md)。

### C. 本机编译

```sh
make native                         # 宿主 Linux，产物 build/native/turing-screen
make win ZIG=/path/to/zig.exe       # 需要 Zig；产物 build/win/turing-screen.exe（主机测试用）
make CC=/path/to/target-gcc         # 由 OpenWrt SDK 提供 TARGET_CC 时用包 Makefile 更合适
```

根 Makefile 自动识别 `openwrt/package/.../src` 或 feed checkout 的 `package/.../src`；Linux 需 `-pthread -lm`。Windows 只用于分析/测试，不是 OpenWrt 依赖。

## CLI 与 JSON

常用：`--config FILE`、`--root DIR`（夹具根）、`--once`、`--preview OUT.png`（不配 `--send` 为干跑不碰屏）、`--send`、`--json`、`--iface NAME`、`--temp-source IDS`（最多 6）、`--disk MOUNT`、`--brightness N`、`--interval SEC`、`--show-memory 0|1`、`--show-disk 0|1`、`--delta 0|1`、`--stats-file FILE`、`--list-temps|--list-ifaces|--list-disks`、`--find-panel`、`--wait-panel MS`、`--invert/--mirror`、`-h/-V`。**v3 已移除 `--cpu-first`、`--top`、`--show-threads`。**

`--json` 顶层：`hostname`, `uptime_sec`, `cpu{ncpu,shown,avg_usage,cores[{usage,freq_mhz}]}`, `net{iface,present,rx_bps,tx_bps,link_mbps,up}`, `temp{valid,id,short_label,label,temp_c}`（向后兼容的第一项）, `temps[{valid,id,short_label,label,temp_c}]`（1–6 按选择顺序）, `mem{...}`, `disk{valid,mount,source,fstype,total_kb,available_kb,used_kb,used_pct}`。**没有 `threads`、`page_first`。** `cores` 始终全部逻辑核。

`/tmp/turing-screen-refresh.json` 含 pid/interval_ms/offset_ms/frames/steady_samples/avg_refresh_ms/min/max/last/full_frames/avg_full_refresh_ms/measured，仅成功发送后更新；ctl 只信任 PID 匹配的当前进程统计。调试可设 `TS_TRACE_FRAMES=1`。

## 目录

```text
openwrt/package/turing-screen/  OpenWrt 包（正式 v3 源码）
  Makefile, src/, files/{init,hotplug,config,ctl,licenses/,luci/}
src 由 openwrt/package/... 持有；feed 仓库包位于 package/turing-screen/
docs/release-3.0.0.md         v3 正式改动、实测、验证边界、部署与回退
docs/preview-v3.md             已采纳预览设计/数据（冻结历史）
docs/release-2.0.md            v2 的磁盘/刷新/LuCI 基础（历史）
docs/release-1.2.md            大字/多温/LuCI 初版（历史）
docs/protocol.md                厂商协议字节与反编译出处
docs/router-h69k.md, verification.md, openwrt.md  实机/验证/构建历史记录
tests/fixture_feed.mjs          Linux /proc+/sys 夹具（1–64 核、6 温、5 文件系统）
tests/test_thresholds.c         阈值/唯一色条像素断言；test_delta.c 脏矩形性质测试
tests/output-v3-final/          v3 最终 PNG/JSON/断言/阈值/增量结果
tests/router-v3/                H69K 部署、LuCI 5↔6 温 E2E、实机预览、状态
docs/images, docs/data          文档引用最终预览与数据副本
dist/                          发布归档与预览归档（历史预览仅参考）
tools/                         SSH/浏览器/构建辅助脚本（不含凭据）
```

## 验证与限制（先读）

- **通过并已现场确认**：H69K 上 v3.0.0 PID7240 running，六温/br-lan/0.5s，用户答「正常：四核同屏，单条颜色随负载，六温度全部清晰可见」。真实 Edge LuCI 取消一温→5 个→保存→PID变更→reload仍5个→恢复第六个→6个→reload保持；两次均即时生效。真实 H69K 只读预览图见上。
- 最终本地回归：`tests/output-v3-final/assertions.txt` **82 PASS / 0 FAIL**（2/4/6/8 全核与频率；1–6 温顺序/读数/短名；超限6+警告；无效/全无效；UCI list/comma；PNG）；`threshold-checks.txt` **42 PASS**；`delta-render-test.txt` 300 轮随机性质 + 真实渲染帧测试通过。阈值边界图是直接构造的合成快照，其它带 `openwrt-fixture` 是合成夹具；H69K 图才是真机读数。实物观感由用户目视，并非相机逐像素截图验证。
- 2/4/6/8 是这轮验收且已画图检查；1/3/5/7/>8 只是自动归入相邻模板/紧凑回退，生产 v3 未对所有这些核数逐一做完整回归。H69K 实际是 4 核。
- H69K 已真机通过 CDCAcm 枚举、usb/tty unbind/bind 热插拔自动停/启（v2 同源机制，v3 保留，v3 本身未重复拔插）；其它路由器/内核需 `cdc_acm` 并自测。没有做完整 OpenWrt SDK 打包；没做物理拔线/断电掉线测试；没有厂商协议抓包/屏帧回读。
- 刷新下限是最近 32 个真实稳态样本的自适应均值，随变动面积变；整屏首帧约 1.78s 是预热。0.5s 是目标周期，实测稳态平均约 0.12–0.15s 送完，慢时跳拍不补发。

## 许可与署名

MIT（见 [LICENSE](LICENSE)）与第三方保留声明（[NOTICE](NOTICE)）。stb_truetype 为 public domain/MIT，Rajdhani 与 JetBrains Mono 为 SIL OFL 1.1，许可证全文随包保留。**由 DeepSeek 完成。**
