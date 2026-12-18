# v1.2.0：大字重排、多温度、增量刷新与 LuCI 控制页

发布日期：2026-12-19。本文是 v1.2.0 的当前说明；[verification.md](verification.md) 与 [router-h69k.md](router-h69k.md) 中较早的 1.0.0 记录保留为历史基线。v1.2 在 H69K 上已完成用户目视确认。

## 1. 用户看到的变化

- **大字、紧凑**：CPU 每核占用/频率改成最多四核一页的大号 2×2 读数，温度和网口使用大号数字；内存、线程、抬头同步放大。四核单温、四核四温、Top 1/5/8、8/16/20/32 核和关闭内存/线程的预览均已渲染检查。
- **多个温度同时显示**：在 LuCI 勾选最多四个来源，屏幕并排显示短名与温度。H69K 当前四项为 CPU `cpu_thermal`、GPU `gpu_thermal`、WiFi 0 `mt7915_phy0`、WiFi 1 `mt7915_phy1`。
- **LuCI 控制页**：现有管理界面进入「服务 → 图灵智显屏幕」。可查看 USB/服务状态、实时离屏预览，修改启用开关、亮度、间隔、网口、温度多选、内存/线程开关、Top N、朝向、串口和增量刷新；保存后实际重启服务并采用新值。
- **刷新更快**：实机逐帧计时，整屏仍约 1.89 秒；默认增量刷新只发送变化矩形，稳定状态为 0.11–0.39 秒/帧。H69K 最终使用目标周期 0.5 秒，四温大字版在真实屏上持续更新。

![H69K 真机四温大字预览](../tests/router-v5/router-preview4.png)

*上图为从 H69K 真实 `/proc`、`/sys` 采样并离屏渲染后取回的 PNG（480×320），不是 Windows 假数据。真机像素由用户目视确认，未逐像素比对。*

![H69K LuCI 屏幕控制页](../tests/router-v5/luci-final-top.png)

## 2. 显示与分页规则

- 每帧最多显示 **4 个逻辑核**，四核以内一屏全显。超过四核时按 C0–C3、C4–C7…分页，标题显示实际范围和总数，例如 `5-8/8`；守护进程每次刷新轮换到下一页。
- 例如 32 核会按 8 页循环。实测守护输出 `page_first = 0,4,8,12,16,20,24,28,0,4,8,12`；每行 JSON 的 `cores` 都含全部 32 项。`--once`/预览默认第 0 页，`--cpu-first N`（零基）可选另一页。
- 最多 64 核会被采集和输出；屏幕每帧最多四核是为了保住放大后的字号。CPU 总览 AVG 是当前页四个核的应用占用平均值。
- 温度最多同时 4 项；一页可显示 1/2/3/4 个温度块。`short_label` 是屏幕标题（如 `CPU`、`GPU`、`WiFi 0`、`tmp102`），完整 chip/label 保留在 JSON 的 `label`。
- 隐藏内存或线程后，空间会分给温度/网口或放大其余卡片；线程 Top 5–8 使用两列大字并压缩行距，Top 1–2 保持小面板。

## 3. 配置与安全回退

程序仍读取 `/etc/config/turing-screen` 的 `main` 段。v1.2 新增默认开启的 `delta`；`temp_source` 可为 `auto`、逗号 ID 列表，或 UCI `list temp_source`（解析时合并为同一有序列表）。包内默认仍为 `interval '2'`、`top_n '3'`；H69K 现场调为四温、`interval '0.5'`、`delta '1'`、`top_n '5'`、`iface 'br-lan'`。

```sh
# 可选多温：先删旧的单值/列表，再追加真实枚举到的 id（最多取前四个有效项）
uci -q delete turing-screen.main.temp_source
uci add_list turing-screen.main.temp_source='hwmon0/temp1_input'
uci add_list turing-screen.main.temp_source='hwmon1/temp1_input'
uci set turing-screen.main.iface='br-lan'
uci set turing-screen.main.delta='1'
uci commit turing-screen && /etc/init.d/turing-screen reload
```

回退行为（均有夹具回归）：

| 配置情况 | 程序行为 |
|---|---|
| 列表中含不存在 id，但也有有效 id | 对每个无效项打印 `not found, skipped`，继续使用有效项并保持原顺序 |
| 全部指定 id 无效，但系统有传感器 | 打印 `no valid temperature source, falling back to auto`，用 auto 评分选择一个 |
| 系统完全没有温度传感器 | 打印 `no temperature sensor found`，JSON `temps: []`、`temp.valid: 0`，屏幕温度块显示 `--`，其余监控照常，exit 0 |
| 重复 id / 超过四个有效 id | 重复项去重；只保留前四个并打印被忽略项 |
| 旧配置仅一个 `option temp_source` | 继续有效，显示为一个来源 |

LuCI 保存时 `uci.apply()` 已触发 procd 的 config change；页面现在只轮询新进程 PID、设备就绪后报成功，**不再额外显式 reload**。停用开关写 `enabled '0'` 并停止服务释放 tty，重新启用会启动新 PID 并重新初始化面板；实测保存到重新绑定约 1.5–2.5 秒。

## 4. LuCI 页面与安装文件

包目录 `openwrt/package/turing-screen/` 现在安装：

- `/usr/bin/turing-screen`（纯 C11 静态 musl 可执行文件或由 OpenWrt SDK 编译）；
- `/etc/init.d/turing-screen`、`/etc/config/turing-screen`、`/etc/hotplug.d/tty/20-turing-screen`；
- `/usr/libexec/turing-screen-ctl`：仅提供固定动作 `status | temps | ifaces | preview | apply`，预览写到固定 `/tmp/turing-screen-luci-preview.png`，服务状态/枚举用真实系统只读采集；
- `/usr/share/luci/menu.d/luci-app-turing-screen.json`、`/usr/share/rpcd/acl.d/luci-app-turing-screen.json`；
- `/www/luci-static/resources/view/turing-screen/control.js`：自包含 JS 视图（无前端构建步骤）；
- `/usr/share/turing-screen/licenses/`。

包元数据依赖 `+kmod-usb-acm +luci-base`。本机 H69K 是 apk 系统、LuCI 26 / Argon 3.2，部署是上传这些独立文件并保留 `/root/ts-v1.0.0-backup/` 供回退；没有伪造或声称已构建 ipk/apk。本仓库仍在源码树/SDK 可用时通过包 Makefile 构建，未在本机实际跑 OpenWrt SDK。旧版/其他 LuCI 主题兼容性未测；在已测 Argon 页上用少量全局 CSS 隐藏了主题自动追加的重复页脚按钮，并修正标题在白底上的对比度。

浏览器实测（Windows Edge headless + Playwright，真实登录 H69K）：保存 `eth1`、1 s、亮度 75、Top 3、三个温度后进程/配置/重载均一致；再保存最终 `br-lan`、0.5 s、亮度 80、Top 5、四个温度，2.1 秒内页面显示新 PID，日志只有一组新进程启动。停用提示「已释放 USB 串口」，再启用出现新 PID，最终运行时 `enabled=1/running=1/device=ttyACM0`。页面预览经真实 `/proc` 采样，四核大字、四个温度与屏幕一致。

## 5. 增量刷新实现与真机数据

协议没有改变：CDC-ACM `1a86:5722`，115200 8N1，DTR/RTS；初始化仍 opcode122 镜像 → opcode121 方向/尺寸 → opcode110 亮度 → opcode197 区域头 + 10 ms + RGB565 小端像素。厂商原程序也支持 opcode197 的任意矩形，只是旧项目一直发整屏。

`delta=1` 时：

1. 首次、重连及回退时发一次完整 480×320 整帧。
2. 之后把新旧帧按 16×8 小块比较，按水平带合并相邻脏块（允许跨 1 个干净块），相同 x/宽度的上下脏带再垂直合并为不相交矩形。
3. 每个矩形用 opcode197 `(x,y,x+w-1,y+h-1)` 发紧凑行像素；完全没有变化就不写串口。矩形规划上限 2048，超出或分配失败自动整屏，不丢帧。`--delta 0` 或 LuCI 高级选项可切回整屏。
4. `TS_TRACE_FRAMES=1` 时只在 stderr 逐帧打印 `frame N full|delta rects=R pixels=P bytes=B send=S`；`bytes` 含头与 10 ms 等待造成的耗时，不表示等量串口带宽。默认关闭。

### H69K 逐帧实测（RK3568/ImmortalWrt aarch64，真实屏 /dev/ttyACM0）

| 场景 | 结果 |
|---|---|
| 旧 v1.0.0 短测基线（整次 `--once --interval0.1`，含启动/初始化） | 2.59–2.60 秒；同命令只预览不发屏 0.16 秒；扣除固定开销推算送帧约 1.9 秒 |
| 新 v1.2.0，`delta=0`，interval1 | 12 秒内 6 个整帧；首帧 1.774 秒，稳态 1.796–1.895 秒/全屏，307206 B（307200 像素字节 + 6 B 矩形头） |
| 新，`delta=1`，interval1 | 首个整帧后 10 次增量，15–28 个矩形、6.4–16.5 K 像素，发送 0.154–0.363 秒/帧 |
| 新，`delta=1`，interval0.5（最终配置） | 12 秒窗口：1 个首帧 + 19 次增量；增量矩形 11–31 个、6.1–17.0 K 像素、12.4–34.2 KB（含头），发送 0.113–0.386 秒、中位约 0.164 秒；约每秒两次变化帧，无积压 |

约 **8 倍**的稳态单帧发送提速来自减少发送的像素面积，不是把 interval 强行调小。最终 0.5 秒目标下采样+渲染+发送仍留有余量，观察到完整 19 次增量；但实际耗时随变化量和路由器负载浮动。首次整帧仍需约 1.78 秒，此后更快。计时来自程序在真实串口 write 调用两侧的单调时钟；未抓 USB 总线包。

## 6. 最终回归

- Windows 最终源码二进制：`tests/output-v12-final/` 下 14 个布局/配置 PNG 均为 480×320、461223 B 未压缩 PNG，逐张读图确认；37 条自动断言全部通过（四核占用/频率、线程序、速率/内存、四温短名与顺序、UCI list、无效回退、五选四警告、8/16/20/32 核每核占用频率与 JSON 全量）。
- 无温度传感器根目录（移除 hwmon 与 thermal）：exit0，温度 `--`，其余 CPU/内存/网口/线程正常；独立失败原因与警告见对应 `*.err.txt`。
- 32 核守护（刻意无效端口，不向真实屏发送）12 条 JSON：`page_first` 以 0,4,8,…,28 循环，每行 `shown=32` 且 `cores` 长度32；自适应四核分页有效。
- 真机：用户最终回复「正常：大字号仪表盘，CPU 四核大字，四个温度（CPU / GPU / WiFi 0 / WiFi 1），无重叠或裁切」。H69K 最终 PID 13372，配置用 `turing-screen-ctl status` 和 fd3→/dev/ttyACM0 现场复核，线程采样含守护自身时会显示 `turing-screen`。
- 其余架构（x86_64、armv7 hf、mipsel、mips 大端）仅完成静态 musl 交叉构建和 ELF 静态链接检查，没有硬件实跑；Windows 构建/预览用于开发回归。H69K 的 0.5 秒为真机调优值，**包的通用默认仍为2秒**；未验证路由器重启后的自动启动、USB 热插拔及所有外置网卡的温度命名。

## 7. 最终产物校验

| 目标 | 大小（字节） | SHA-256 |
|---|---:|---|
| x86_64-linux-musl | 2829504 | `f91f679680fd8dc6d17ae1b78ed339f6ec8d958f28f9bad6526a935a3d501c0d` |
| aarch64-linux-musl（H69K） | 2907192 | `79a36f92e2ceea761f1dd9ef113cab8b99096bd447dbcf326eb4eda920c4447f` |
| arm-linux-musleabihf | 2555904 | `c7a87bcc3de72c502535d70334a8f30ed09ca263ae5f490bfef5de707f005565` |
| mipsel-linux-musleabi | 2498172 | `16a02b14f0d6c6a769ba24c61fa8741468ab747e0f7ad471da592bb3802d0d7c` |
| mips-linux-musleabi（大端） | 2505932 | `5472582176e71822c42ff92a02534c265ae4bc4feb60512cf901b3df563eee85` |
| x86_64-windows-gnu | 1075712 | `b121a9caa334a60be3c331082aad04a18480d819cc84ab1b7b1bc41e4db0b7ea` |

五个 Linux 产物为静态 musl ELF，无 PT_INTERP/PT_DYNAMIC。H69K 安装的 `/usr/bin/turing-screen` 哈希与上表 aarch64 一致；现场配置哈希 `292433d8158c848c5839e889665fc6594e85c509db1b79f6ae3846c74115f8a0`，版本字符串 `turing-screen 1.2.0`，常驻内存约 4.4 MB RSS。

## 8. 真机回退

`/root/ts-v1.0.0-backup/` 保留了部署前 v1.0.0 二进制、旧配置、init 与 hotplug。需要回退时恢复这些文件并 `/etc/init.d/turing-screen restart`；LuCI 新增的 view/menu/ACL/ctl 可以移除，但不影响旧服务。最终服务保持启用和运行，未改无关网络/UCI设置，未把 SSH 密码写入项目或日志。
