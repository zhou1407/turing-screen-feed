# turing-screen 4.1.1 发布说明 — 修正图灵屏亮度方向并部署 H69K

日期：2026-12-23（Asia/Shanghai）。版本 `4.1.1`。问题复盘、实现、验证、部署与文档：DeepSeek。

## 1. 问题与结论

H69K 用户反馈：**屏幕实际亮度与设置相反，旧的 0% 最亮、100% 最暗**。v4.1.0 的亮度命令在 [src/screen.c](../openwrt/package/turing-screen/src/screen.c) 把 `round(percent×255/100)` 直接作为 opcode 110 的 `a1` 原始值；该面板背光的光强响应是互补方向。

v4.1.1 保留面向用户的直观语义并转换到线上原始值：

```text
direct = round(clamp(percent,0,100) * 255 / 100)
wire_a1 = 255 - direct
pack_header(out, 110, wire_a1, 0, 0, 0)     # 6 字节
```

- `brightness_wire_raw()` 是纯函数；`brightness_wire_command()` 是唯一生成该命令的位置，`ts_screen_init()` 经原来的串口 `write_raw()` 发送 6 字节。
- **只改亮度数值**。镜像 opcode 122、方向 opcode 121/480×320、500 ms 等待、帧内容和 delta、网络、温度、内存/磁盘、旋转渲染的代码路径未改。
- 公开/UCI/LuCI 范围仍是 `brightness 0..100` 整数。越界输入在 wire 层夹取到 0 或 100，拒绝非法 LuCI 输入的逻辑保持。
- `PKG_VERSION` 与 `TS_VERSION` 升为 4.1.1；CLI `--help` 与 UCI 模板注明 `0 dimmest, 100 brightest`。
- **数值迁移**：旧 `0` 是实际最亮，修正后等效最亮是 `100`；旧 `80` 实际较暗，修正后设 `80` 会更亮。v4.1.1 升级本身不写用户 UCI 值。本次为恢复用户已习惯的最亮，最终把 brightness 从旧 `0` 调成新 `100`。

## 2. 真实屏幕三档目视（用户反馈，非仪器测量）

H69K 上每档间隔等待用户实际看屏回答。低档为部署后现有 `0`；中、高档是**真实 Edge 打开 LuCI → 拖动/设置滑块 → 点击保存并应用 → 等新 PID → 重新加载确认持久**，不是只用 CLI 或修改内存值。

| 用户设置 | 线上 `a1` | 6 字节命令 | 用户真实反馈 |
|---:|---:|---|---|
| **0%** | 255 | `3F C0 00 00 00 6E` | 「明显变暗了，但仍可辨认内容」——比旧最亮状态暗 |
| **50%** | 127 | `1F C0 00 00 00 6E` | 「比刚才更亮，但还没有到以前最亮的感觉」 |
| **100%** | 0 | `00 00 00 00 00 6E` | 「比 50% 更亮，恢复到以前最亮的状态」 |

这证明用户可感知的方向是 **0% 最暗 → 50% 中间 → 100% 最亮**，修正了反馈的反向问题。结论范围是方向/相对变化及边界；没有测得亮度百分比与 cd/m² 的线性关系，不宣称 50% 光度是 100% 的一半。

目视回答记录：[tests/router-brightness/user-observations.json](../tests/router-brightness/user-observations.json)。卡片 `h69k-brightness-low-v411` 回答 `low-dim-visible`、`h69k-brightness-mid-v411` 回答 `mid-brighter-than-low`、`h69k-brightness-high-v411` 回答 `high-brightest-confirmed`。

## 3. 测试证据

### 3.1 真实发包函数：464 检查、0 失败

[tests/test_brightness_v411.c](../tests/test_brightness_v411.c) 直接包含生产 `screen.c`，调用真实的 `brightness_wire_command()`；不是重写一份模拟算法。对 `p=-10..110` 每档：检查按补码的精确 `a1`、打包后的六个字节与 opcode 110、只写 6 字节不碰缓冲其余部分；对 0..100 每档检查 raw 严格递减；越界值验证两端夹取。输出 [brightness-protocol-test.txt](../tests/output-v411/brightness-protocol-test.txt)：`RESULT: 464 checks, 0 failures`。样例：`0→255`、`1→252`、`25→191`、`50→127`、`80→51`、`99→3`、`100→0`；`-10→255`、`110→0`。

### 3.2 回归（最终 v4.1.1 源码重编）

| 测试 | 结果 | 产物 |
|---|---|---|
| 单条占用色条阈值/无下层次像素 | 0 failures，41 个 PASS 行 + 最终总判定 | [regression-thresholds.txt](../tests/output-v411/regression-thresholds.txt) |
| 增量矩形与真实帧规划 | `DELTA TEST PASSED: all checks OK`；稳态整数像素6.2%，矩形29 | [regression-delta.txt](../tests/output-v411/regression-delta.txt) |
| 5 成员 br-lan 增量求和/非桥/wlan增删/WAN 默认路由 | `17 PASS, 0 FAIL` | [regression-net.txt](../tests/output-v411/regression-net.txt) |
| 亮度命令 | `464 checks, 0 failures` | [brightness-protocol-test.txt](../tests/output-v411/brightness-protocol-test.txt) |

与 v4.1.0 归档逐文件比较：最终源码功能性变化仅 `screen.c`、`ts.h/main.c/Makefile` 的版本与提示、LuCI 亮度文字与配置注释。`metrics.c`、`render.c`、`config.c`、`util.c`、`png.c`、`init`、`ctl`、hotplug 与 ACL/menu 均未改。测试中无 H69K 网络/其他服务写入。

### 3.3 真实 LuCI 保存与持久

- 更新后首次打开：`STATE 屏幕服务运行中 | PID 22505 · /dev/ttyACM0`，`v4.1.1`，页面亮度值 0，标签实际 innerText 是 **「屏幕亮度（0% 最暗 → 100% 最亮）」**，说明写明“数值越高屏幕越亮…驱动会按面板的亮度极性换算原始寄存器值”。页面 `PAGE_ERRORS []`，六温仍选、0°布局480×320、LAN 汇总五成员与 WAN eth3 指标仍加载。[luci-brightness0-probe.txt](../tests/router-brightness/luci-brightness0-probe.txt)、[控件截图](../tests/router-brightness/luci-v411-brightness-controls.png)。
- **0→50**：滑块填入 50，输出 `50%`；点击保存，提示「已保存并应用 · 新进程 PID 30202 正在驱动 /dev/ttyACM0」，版本 v4.1.1。重载后仍 50、PID 30202 不变；六温 IDs、iface br-lan、wan_iface auto、show_wan true、rotation 0、interval 1、disk auto、showmem/showdisk/delta/enabled true、逻辑480×320 全部与操作前相同；`BROWSER_ERRORS []`。[luci-set50-e2e.txt](../tests/router-brightness/luci-set50-e2e.txt)。
- **50→100**：真实滑块输出100%，保存后新 PID 31528，日志 `panel ready ... brightness=100%`；重载后仍100/PID31528，且全部非亮度设置保持一致；`BROWSER_ERRORS []`。[luci-set100-e2e.txt](../tests/router-brightness/luci-set100-e2e.txt)、[最终高亮页面](../tests/router-brightness/luci-v411-brightness100-reloaded.png)。
- UCI 确认最终 `brightness='100'`，下节列出其它项。H69K 中亮度变化会重建 daemon 并对控制器重初始化；上面实际变亮与截图/配置持续一致支持保存生效。

## 4. 最终 H69K 运行状态、部署与回退

主机 `192.168.2.1`（H69K，RK3568/aarch64，ImmortalWrt）。`/usr/libexec/turing-screen-ctl status`：

```json
{"running":1,"enabled":1,"pid":31528,"device":"ttyACM0","version":"turing-screen 4.1.1","usb":["ttyACM0"],"refresh":{"pid":31528,"interval_ms":1000.000,"offset_ms":500.000,"frames":242,"steady_samples":32,"avg_refresh_ms":163.785,"min_refresh_ms":87.743,"max_refresh_ms":210.437,"last_refresh_ms":164.206,"full_frames":1,"avg_full_refresh_ms":1766.846,"measured":1}}
```

这是某一时点快照，帧数和均值随后继续变化。PID31528 实连 `/dev/ttyACM0`，2 线程，RSS 约5036 kB；日志有 `starting monitor loop (iface=br-lan wan=on/auto ... disk=auto rotation=0 interval=1.000s)`、`WAN counter source eth3`、`panel ready on /dev/ttyACM0 (480x320, invert=0, mirror=0, brightness=100%)`。最终一次 ctl 干跑预览 [h69k-v411-final.png](../tests/router-brightness/h69k-v411-final.png) 480×320、461223B、SHA-256 `5d146de729975d0279df2aab687d85be5cacb8cdee1b676520b2719fc1ad6654`；是离屏逻辑预览，真实屏内容由持续发帧日志与用户三档亮暗确认，不等于照片。完整快照 [final-state.txt](../tests/router-brightness/final-state.txt)、[final-hashes.txt](../tests/router-brightness/final-hashes.txt)。

### 4.1 最终文件哈希

| 文件 | 字节 | SHA-256 |
|---|---:|---|
| `/usr/bin/turing-screen`（已部署 aarch64） | 3077168 | `b57ae53353f3dee06947852c3c85922bf9ebe230240f32317f7610b80cba1fda` |
| `/www/luci-static/resources/view/turing-screen/control.js` | 47439 | `6a809c9e3126ffe189257344a24ff24424ab99de5b233b5524df83cefa5912c7` |
| `/etc/config/turing-screen`（最终 brightness100） | — | `1735d2eeed20e250dc438848911c5bf72a489f0eb36a379873401af611936c25` |
| 升级前 `/root/ts-brightness-v4.1.1-backup/turing-screen.config` | — | `7fd4dc20e5458f91edf0644fa803284782540e6d09363db0aaad0f3a7438855b` |
| 升级前备份 `/root/ts-brightness-v4.1.1-backup/turing-screen` | 3076720 | `6c5e15c718006b1397b81ad125f96791b3193fec93f5919a73ba5ddcc8637c55` |

最终 UCI：enabled=1、port=auto、iface=br-lan、wan_iface=auto、show_wan=1、temp_source=`hwmon0/temp1_input,hwmon1/temp1_input,hwmon3/temp1_input,hwmon4/temp1_input,thermal_zone0,thermal_zone1`、brightness=**100**、interval=1、rotation=0、invert=0、mirror=0、delta=1、show_memory=1、show_disk=1、disk=auto。只调整了 brightness 语义对应的数值，其余设置保持。

### 4.2 安装步骤与备份

1. 用户在旧 4.1.0、brightness0、rotation0 时目视反馈反向。先读服务状态并备份到 `/root/ts-brightness-v4.1.1-backup/{turing-screen,turing-screen.config,turing-screen-control.js,turing-screen-ctl}`。备份 binary 为 `6c5e15…`，config `7fd4dc…`，JS `bdc3a383…`，ctl `454dc902…` 旧文件；证据 [preflight-backup.txt](../tests/router-brightness/preflight-backup.txt)。
2. 上传最终 aarch64 和新的 LuCI JS 到 `/tmp/ts-v411-stage`，在目标用 `sha256sum -c` 验证 `b57ae533…` 与 `6a809c9e…`。先运行暂存二进制 `--version` 得到4.1.1，并用生产配置 `--once --root / --json --preview /tmp/ts-v411-preinstall-preview.png --interval 0.3` 离屏干跑 exit0、WAN counter source eth3。
3. 同目录临时文件设权限后 `mv` 原子替换两个文件；仅 `/etc/init.d/rpcd reload` 刷新前端资源及 `/etc/init.d/turing-screen restart`。**未写 UCI**，升级后先显示旧数值 brightness0 对应新的最暗档。之后用户目视低档；用真实 LuCI 依次保存50、100（上述）。没有重装/修改 kmod、网络、防火墙、系统密码与其它服务。
4. 证据 [deploy-output.txt](../tests/router-brightness/deploy-output.txt)、[predeploy-state.txt](../tests/router-brightness/predeploy-state.txt)、[after-deploy-low-state.txt](../tests/router-brightness/after-deploy-low-state.txt)、[set50-state.txt](../tests/router-brightness/set50-state.txt)、[set100-state.txt](../tests/router-brightness/set100-state.txt)。

**回退**（用户通过自己的 SSH/终端操作）：停止本插件服务，把备份目录中的 `turing-screen` 恢复到 `/usr/bin/turing-screen`、`turing-screen-control.js` 到 `/www/luci-static/resources/view/turing-screen/control.js`，再执行 `/etc/init.d/rpcd reload` 与 `/etc/init.d/turing-screen restart`，即可回到 4.1.0。配置备份副本是 brightness0；回退后可把 UCI brightness 改回0以恢复旧最亮，或用备份覆盖 `/etc/config/turing-screen`。不要用新模板覆盖用户其它设置。升级只替换了本插件两个文件并调整 brightness 数值，没有删改其它文件。

### 4.3 六平台最终产物（同一最终源码）

Zig 0.17.1，`-O2 -std=c11 -D_GNU_SOURCE -Wall -Wextra`；六目标全部 exit0、日志0警告。哈希来自 [build/v411-build-summary.json](../build/v411-build-summary.json)，可执行位于归档 `bin/<target>/`。

| 目标 | 字节 | SHA-256 |
|---|---:|---|
| x86_64-linux-musl | 2999776 | `10b46337d216c6a00264edb7740c03cc1c8a56bceff4dae6165e57b0ad53eac2` |
| aarch64-linux-musl（**H69K已部署**） | 3077168 | `b57ae53353f3dee06947852c3c85922bf9ebe230240f32317f7610b80cba1fda` |
| arm-linux-musleabihf | 2716348 | `0f70cb9a9e2a6bb55a1cd994db3aeed6dd0f371778bfb196badc8c185f64cea3` |
| mipsel-linux-musleabi | 2657860 | `c9d323b33a22ad5cc1357c92c43678ec3ffe399a82550117ab0f2d2070942629` |
| mips-linux-musleabi（大端） | 2665640 | `944f4f99c888306762cab3bb0b559c6819cbe0561b7ab15720b7a743fcb9f348` |
| x86_64-windows-gnu（本机测试） | 1104384 | `c619122f61da61419c1a4a29f78cd9070459e587b1dbdc0229fa4cd618a7ee12` |

归档位于 `dist/turing-screen-4.1.1.tar.gz`，内含 246 条 SHA256SUMS 清单项目（另含清单自身共 247 文件）。归档解压到隔离目录后逐项验证，0 不匹配。归档文件自身的最终字节数、SHA-256 与时间保存在归档外的 `dist/release-4.1.1-receipt.json`，避免文档自我引用导致哈希循环。历史 `turing-screen-4.1.0.tar.gz` 和更早版本保留。

## 5. 影响与限制

- **升级后同样的数字会得到不同亮度**。这是修复方向的必然：新0/50/100实测从最暗到最亮；之前旧设置数值不能直接照搬。H69K 最终选择100%对应修正前最亮观感；普通部署默认仍80%，新80%对应 raw51 属较亮但非最高档。
- 修正范围是6字节初始化命令。屏幕背光是否随 raw 灰度线性/指数变化未测，不增加未经验证的 gamma 或百分比到感知亮度映射；只做互补原始值并验证用户三档。硬件 raw 值的范围来自厂商反编译，未做示波器/抓包。
- 测试证明线包、保存/重启、用户目视，但不声称做了光度计测量、相机记录、逐像素色度或所有面板批次一致性；实物反馈仅 H69K 这一块屏。
- 另一台 x86 OpenWrt 设备 `192.168.1.1` 仍为早先的 v4.0.0，本轮没有升级。公开 GitHub feed 没有本轮推送；归档在本地 `dist/`。未改系统密码，未动其它服务。
- 仍建议只对可信内网开放 LuCI；`192.168.1.1` 原有无密码警示属于之前安装任务，本任务未修改认证策略。
