# turing-screen 2.0.0 发布说明与验证记录

日期：2026-12-19。**本项目由 DeepSeek 完成设计、实现与验证。** 本文件对应当前 v2；v1.0/v1.2 文档保留为历史证据，不再描述现行 UI。

## 1. 本轮需求与结果

| 要求 | 实现与证据 |
|---|---|
| 去掉线程占用显示，换成硬盘空间 | 采集/JSON/渲染/CLI/UCI/LuCI 中的进程线程全部去掉；以 `disk{valid,mount,source,fstype,total_kb,available_kb,used_kb,used_pct}` 和绿色用量卡替代。旧配置 `show_threads/top_n` 只告警忽略；新 LuCI 无这两个控件。 |
| 保留并继续加大字体，排版紧凑、柱状图 | CPU 每页 4 核，2×2（4 核）大号占用/频率双柱；内存、磁盘 `%` 大字+绝对刻度用量柱（25/50/75% 刻度）；多余温度 ribbon 最多四格；网络/温度大数字。逐张读图确认默认、1/2 核、8/32 核、单/两/四温、隐藏内存/磁盘、缺传感器/文件系统效果无叠压。 |
| 实测决定刷新下限，页面可设、保存生效 | 守护记录最近 32 个稳态帧的 `render+send`；LuCI 的 `min` 为 `ceil(avg_refresh_ms)/1000`，无人为上限。真实浏览器拒绝 0.05 s（delta 下限 0.144 s）和 0.15 s（delta 关闭时整屏下限 1.797 s），配置/进程未变；改磁盘和关闭内存卡后 PID 从 5480→8486，重载后设置保持；恢复后 9006。 |
| 采样/显示半周期错相并实测 | 真正 pthread 采样线程 `origin+(k+.5)T`，主线程 tick `origin+kT`，共享完整快照；新 T 重启后重排。H69K trace 见下。 |
| 按需 USB 热插拔，不常驻轮询 | `cdc_acm` 真实 unbind 后服务停止、无 tty/无进程；init 手动 start 返回 0 但不创建实例；bind 后 tty add 自动只启动一个实例；释放后重开。只有目标 VID/PID 的枚举结果才放行。 |
| 发布到 GitHub 的独立 feeds 插件包 | 本归档/仓库 `zhou1407/turing-screen-feed`：OpenWrt feed 根目录、`package/turing-screen/Makefile`、完整源码/文件/许可/协议/测试、独立 git 提交推送与 clean clone 验证见仓库。**DeepSeek 署名见 README/NOTICE/LICENSE 与提交消息。** |

## 2. H69K v2 实机数据（部署对象）

- 主机 `H69K`，Rockchip RK3568 4×ARMv8，ImmortalWrt SNAPSHOT `r0-fe797761` `aarch64_generic`，内核 6.18.66。
- USB：`Bus ... Device ... idVendor=1a86 idProduct=5722`，manuf `Turing`，product `UsbMonitor`，`cdc_acm` → `/dev/ttyACM0`；其他 `ttyUSB0…6` 属于 `0e8d:7127` 数据模块，未被打开。
- v2 aarch64 静态程序 2,994,640 bytes，sha256 `b64cd7c8881b3ccff4e5d519c046c6924d5b32c9f3ad93d2b00f181fc6c7d47e`。v1.2 备份保留在路由器 `/root/ts-v2.0.0-backup`（还有更早 `/root/ts-v1.0.0-backup`）。
- 真实 `--list-disks`：`/overlay f2fs /dev/loop0 total 716.8 MiB used 99.2 MiB avail 617.6 MiB 13.8%`（auto → `/overlay`）；`/ overlay overlayfs` 同用量；`/rom` 只读和伪文件系统被跳过。实际 v2 dry-run：total_kb 734016、available_kb 632384、used_kb 101632、used_pct 13.85。
- 真实传感器：`hwmon0/temp1_input` CPU `cpu_thermal`，`hwmon1/temp1_input` GPU `gpu_thermal`，`hwmon3/temp1_input` WiFi 0 `mt7915_phy0`，`hwmon4/temp1_input` WiFi 1 `mt7915_phy1`（约 44–46℃）；另有 thermal_zone0/1 回退候选。最终配置选择前四项。
- 最终 UCI（由真实浏览器保存并重新载入验证）：`enabled=1 port=auto iface=br-lan brightness=80 interval=0.5 show_memory=1 show_disk=1 disk=auto delta=1 invert=0 mirror=0 top_n/show_threads 已移除`，`temp_source=hwmon0/temp1_input,hwmon1/temp1_input,hwmon3/temp1_input,hwmon4/temp1_input`。

### 2.1 实际渲染预览（从 H69K 取回的 RGBA/PNG 预览，480×320，461,223 B）

![H69K v2 real sampled preview](images/router-v2-h69k.png)

画面：H69K 4 核占用约 6%/0/0/0%（空闲）+ 全 816 MHz，CPU/GPU/WiFi0/WiFi1 四个温度，MEM 7%，DISK `/overlay` 14% 绿柱，NET `br-lan` 1000M。最终显示是同一渲染函数输出到屏，PNG 只是离屏保存，干跑不写屏。

### 2.2 LuCI 真浏览器与动态下限

![Actual v2 LuCI page](images/luci-v2.png)

真实 Edge（Playwright，1440×1050）登录 `http://192.168.2.1/cgi-bin/luci/admin/services/turing-screen`：标题白字可读，状态为运行中 PID/设备，页面实时指标与磁盘值正常，无 JS pageerror。`#ts-disk` 可选 auto→`/overlay`、`/overlay`（f2fs 13.9% 99.4/717 MiB）、`/`（overlay 同值）；页面温度仍可多选四项，不再有线程/TopN 控件，主题多余底部按钮隐藏。

- 探测时页面从 `/tmp/turing-screen-refresh.json` 读到 `avg_refresh_ms≈143.2`、32 个稳态样本，动态显示下限 `0.144 s`。
- 真实浏览器先将 delta 取消：立即按 `avg_full_refresh_ms=1796.7 ms` 得到 `min=1.797 s`，0.5/1 s 预设禁用；提交 `0.15` 被浏览器拒绝，提示整屏平均 1.797 s。重新启用 delta 后 `min=0.144 s`；提交 `0.05` 被拒绝，提示增量平均 0.144 s；读取服务仍 PID5480，UCI interval 仍 0.5，配置未写入，无重启。
- 真实保存 Phase 1：选 `disk=/overlay`，interval `0.3`，取消 `show_memory`，点击保存并应用 → “已保存并应用 · 新进程 PID 8486 正在驱动 /dev/ttyACM0”；页面显示无内存卡（MEM_CARD 计数 1 是隐藏标识，不含可见内存值），磁盘指标 `/overlay · 13.9% · 99.4 MiB / 717 MiB`；刷新页面后 interval/disk/showmem/温度仍保持，新 PID 的实测下限自动出现 0.185 s。
- Phase 2：通过同一真实页面恢复 `disk=auto`、interval 0.5、show_memory、四温、enabled、delta；保存得到 PID9006；刷新后保持。随后热插拔测试重启到 PID10034/10577，trace 后最终 PID11046。

### 2.3 刷新耗时、错相与统计（真实 H69K trace）

`TS_TRACE_FRAMES=1` 临时停 procd 服务后手动运行一次 8 s，再 `SIGTERM` 并恢复托管（`tests/router-v2/trace-live.txt`）。节选：

```text
sample 1 at=0.251s   sample 2 at=0.751s   sample 3 at=1.251s ...
frame 1 full  at=0.501s rects=1  pixels=153600 bytes=307206 render=0.002s send=1.785s total=1.787s
frame 2 delta at=3.000s rects=9  pixels=4864   bytes=9782   render=0.001s send=0.093s total=0.094s
frame 3 delta at=3.500s rects=8  pixels=4096   bytes=8240   render=0.001s send=0.083s total=0.084s
frame 4 delta at=4.000s rects=7  pixels=2816   bytes=5674   render=0.001s send=0.073s total=0.074s
frame 5 delta at=4.501s rects=8  pixels=5120   bytes=10288  render=0.001s send=0.083s total=0.084s
frame 6 delta at=5.001s rects=12 pixels=5888   bytes=11848  render=0.001s send=0.122s total=0.123s
frame 7 delta at=5.501s rects=18 pixels=9088   bytes=18284  render=0.001s send=0.184s total=0.185s
frame 8 delta at=6.001s rects=14 pixels=8192   bytes=16468  render=0.001s send=0.144s total=0.145s
frame 9 delta at=6.501s rects=11 pixels=7680   bytes=15426  render=0.001s send=0.113s total=0.114s
frame10 delta at=7.001s rects=11 pixels=6656   bytes=13378  render=0.001s send=0.113s total=0.114s
frame11 delta at=7.501s rects=11 pixels=7424   bytes=14914  render=0.001s send=0.113s total=0.114s
```

真实物理节拍 0.5 s；稳态帧间 0.5 s（3.0→3.5→4.0→4.5→5.0→5.5→6.0→6.5→7.0→7.5），最后样本 4 次 0.114 s、平均 113 ms。首个整屏占用约 1.79 s，跨越采样槽后从下一合法格点继续、不补帧；首个整屏后的统计写入/追拍使首个 delta 在 3.0 s 才落 tick，此后稳定。采样线程 trace 的 .251/.751/.1.251/... 与显示 tick 相差约 0.250 s，即 T/2。`/tmp/turing-screen-refresh.json` 同一运行的快照：frames=11，steady_samples=10，avg_refresh_ms=113.025，min=73.654，max=184.998，full_frames=1，avg_full_refresh_ms=1786.585，measured=1。

对照 v1.2 基线（此前同一 H69K 实测，记录 `tests/router-v5/bench-*.txt`）：整屏约 1.89 s，增量 0.113–0.386 s，12 s 窗口 20 帧；本轮 v2 将刷新下限与实际耗时自动接起来，并在 0.3 s 成功保存后刷新页面可见新均值，稳态速度不因改 UI 变慢。GPU/无线温度/内存变化较小，稳定时变化区域比忙碌旧样本更少，故均值可能约 0.11–0.15 s。

### 2.4 USB 热插拔按需管理实测

实际写 sysfs `cdc_acm/unbind`、`bind`（真实移除并重建 ttyACM0，触发内核 tty hotplug；不是仅模拟环境）：

```text
04:27:58 unbind → user.notice turing-screen: Turing display removed (remove tty), stopping
          /dev/ttyACM0 消失；/etc/init.d/turing-screen running → 0；pidof → none；ctl running:0 usb:[]
04:28:01 bind → ttyACM0: USB ACM device；user.notice ... present (add tty), starting
04:28:02 PID10034 panel ready on /dev/ttyACM0；仅一个实例
第二次：04:28:12 unbind 停止 PID10034；04:28:14 手动 /etc/init.d/turing-screen start rc=0，
          但 pidof仍无、running=0，日志 'no Turing display (USB 1a86:5722) present; waiting for hotplug'
04:28:15 bind → present add → PID10577；04:28:16 ready。之后 trace 临时结束恢复 PID11046 ready。
```

输出全文：`tests/router-v2/hotplug-test.txt`、`gating-test.txt`。证明空闲时 Linux 内核/OpenWrt hotplug 是监听者，不需要自建轮询守护；无屏靠 init 也不留后台。未做重新冷启动整机测试，但 `start_service` 在无屏时返回 0 且不调用 `procd_open_instance` 的同一路径已被现场手动 start 覆盖；整机重启自动 hotplug add 依赖同一事件链路。未插拔真实的 4G 模块（避免影响网络）；以严格 VID/PID 枚举和实际 ttyUSB 节点在旁时可证不会误选，脚本的 tty 分支仅目标 tty add/remove 时运行且内部还会验证真实目标存在。

## 3. 源码/布局设计

- **渲染（纯软件）**：stb_truetype 烘焙字体，RGB565 在内存中绘制，PNG 编码仅靠标准库风格自行写，帧无 PNG 路径依赖。字体大小沿用 v1.2 放大档并按新面板调整：温度 hero 46px、CPU 占用约 34px、频率 18px、内存/磁盘百分比大字；网口大数字。柱条颜色按量级（黄/橙/红过渡），背景/柱槽/图例固定。
- **页**：每页 4 核自动翻页；每帧的 JSON `page_first` 标明当页起始核。显式 `--cpu-first 28` 可看最后一页（4 核的 `CPU 29-32 / 32`），最后页不满只画实际核，其他卡片位置稳定。`--once` 默认第一页，`--cpu-first` 只影响图不影响 JSON 全核。
- **自动磁盘**：解析挂载与 `statvfs`，跳过只读、tmpfs/devtmpfs、squashfs 系统镜像、pseudo/虚拟挂载；优先持久可写数据/overlay，自动测试 fixture 有 `/overlay(f2fs)`、`/data(ext4)`、`/mnt/usb(vfat 79%)`、`/rom` 只读、`/tmp` tmpfs。显式选择不存在/只读时警告并回退 auto；完全无可用显示 `DISK --`/`no read-write filesystem`。
- **温度**：旧单值 `temp_source` 继续兼容；逗号列表与 UCI list 都可。最多取前四并告警忽略多余，缺项跳过，全缺回退 auto；无任何 hwmon/thermal 时占位。JSON `temp` 为兼容的第一项，`temps[]` 是真正的多选。
- **采集线程**：仅 Linux/Windows 测试版的 pthread/CreateThread + 互斥；主线程取最近 g_shared 快照渲染，不锁住读取期间采样。停信号最多约 100ms 唤醒，join 采样线程后关串口/移除统计。
- **交付/包**：Package Makefile `PKG_VERSION=2.0.0`、`-pthread`、装 usb+tty hotplug 两个文件、ctl、menu/ACL/JS、两字体 OFL、init/config 等；`DEPENDS:=+kmod-usb-acm +luci-base`。

## 4. 自动化/受控回归

- Linux/Windows 共用纯 C 源；本机 Windows 用 Zig `x86_64-windows-gnu` 2.0.0 exe 对 fixture根（`--root`）运行，`tests/output-v2/` 中 14 个以上案例全部 exit0，PNG 480×320、461,223 B，所有 JSON 无 `threads`。用例：default、disk-data、disk-usb-nomem、no-disk、cores1、cores2、cores8_four_temps、cores32_lastpage、no-cards、bad-disk、ro-disk、no-filesystems、no-sensors、legacy-config。
- 夹具值核对：4 核目标 62/23/87/5%、频率 1800/1500/2000/1200 MHz（实测有小幅节拍边界抖动，符合采样公式）；8/32 核额外核心目标来自夹具数组，freq 精确对应；1/2 核真的只报告 1/2 个（修复了夹具曾只增不减的 bug 后重测）。
- UCI 多温：逗号与 list 都在此前 v1.2 回归中验证；v2 保留同解析并再次真实 H69K 配置四温读取正常。v2 旧配置测试：stderr 两条 obsolete 告警后正常加载，磁盘 auto、其余默认工作。
- 测试无文件系统/无温度：exit0，JSON disk.valid0 或 temp.valid0/temps[]，画面安全占位，其他 CPU/MEM/NET 正常。
- 增量矩形算法单元测试（v1.2 加入、v2 未改）：`tests/test_delta.c`，300 轮随机修改通过 property 检查（rects 不相交且 overlay 回放与新旧帧相同），几何/容量失败回退也都验证；见 `tests/output-v2/…` 与 v1.2 记录。
- 32 核分页、各选项的真实 PNG 已人工读图检查；H69K 上 RGB565 实际帧由原厂已验证的 197/像素协议发送。

## 5. 边界与未验证项

- **没有跑完整 OpenWrt SDK/buildroot 的 `make package/.../compile`，也未从 GitHub 在路由器上实际 feeds install**；目标设备是手工安装已验证的静态 aarch64 产物。包 Makefile 是标准本地源码包定义；不同分支 APK 打包器若要求额外 metadata，以你构建日志为准。
- **v2 真机屏上像素的目视确认**：用户对此前 v1.2 大字四温已确认；v2 新增磁盘/柱条的真实屏上观感仍需现场确认。本次最终收尾运行在 Deep sleep（后台无人值守）中，工具拒绝交互提问，因此没有取得 v2 的人工目视确认；只完成了真实 H69K 数据离屏渲染、实际运行进程/帧统计、浏览器保存验证与 PNG 逐图检查。预览 PNG 不能代替人眼对真机面板的验收。
- 断开的只是 cdc_acm 驱动绑定（ttyACM0 真实消失/重建，hotplug remove/add 均触发），不是物理拔插线；整机重启路径未单独重启验证。未拔真 4G 网卡避免断网；非目标设备不触发的逻辑靠严格 ID 检查与脚本分支，未以实际拔卡作破坏性测试。
- 统计是观测值不是硬实时保证：首帧/首帧后的 flash 写入、系统卡顿会跳拍；半周期是调度意图，没有实时内核优先级。长跑温升/数天稳定性、逐帧撕裂仪器测试未做。
- H69K 的 `br-lan` 是有线 LAN 桥（eth1+eth2+WLAN），想专门看 4G 上行需选 `eth3`，Wi‑Fi 可单独选 `WLAN-5G` 或 `WLAN-2.4G`；链路速率界面来自内核报告，部分无线/蜂窝接口显示 unknown。

## 6. 构建指纹

| 目标 | 字节 | sha256 |
|---|---:|---|
| x86_64-linux-musl | 2,915,240 | 71ba2a8a4c20645d89c9d78a2cb5c15dc81356219f88587516146537e8591ce5 |
| aarch64-linux-musl（H69K 部署） | 2,994,640 | b64cd7c8881b3ccff4e5d519c046c6924d5b32c9f3ad93d2b00f181fc6c7d47e |
| arm-linux-musleabihf | 2,633,232 | fe2cdb381d336f6aa89f98d2a93b42c047d628eb8b40a197ea3b17ff0f8a3694 |
| mipsel-linux-musleabi | 2,578,028 | a70dbb355c86fdd2725802e6a8d88796cb96ca776169bca4a7078bde7a885027 |
| mips-linux-musleabi | 2,585,916 | a0e833085a8632311f92a73d8bb29ccc0f4388fa507ce6ddaa6f7d8e97b61344 |

全部 5 个 Linux 目标由 Zig 0.17.1 最终重建 exit 0、编译输出 0 字节警告，文件为静态 ET_EXEC（无 PT_INTERP/PT_DYNAMIC）；Windows 验证 exe 1,082,880 字节 sha256 `8eab99a41c014d845f5913e2f813399f35889d0ad0e00f68e4f47d2191963131`。版本号 `turing-screen 2.0.0`。
其它架构的最终哈希以归档 `SHA256SUMS` 与终检输出为准（本文件在打包前写，发布时以实际最终文件为准）。版本号 `turing-screen 2.0.0`。
