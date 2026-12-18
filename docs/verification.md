# 验证记录

> **版本提示：** 第1–6节是 v1.0.0 的验证（2026-12-19上午），保留为历史。v1.2.0 的字体放大、多温度、LuCI、真机增量刷新实测及37条最终回归见 [v1.2.0 发布记录](release-1.2.md) 和 `tests/output-v12-final/`。

验证日期：2026-12-19（Asia/Shanghai）。范围：RAR 逆向证据、协议的 Windows 实物发送、伪 `/proc`+`/sys` 数据夹具、构建产物检查，以及后续 H69K/ImmortalWrt 真机部署。**最初只有 Windows 实物与静态链接/交叉编译检查；当天在用户提供并授权的 H69K（RK3568，ImmortalWrt，aarch64）上完成实机部署、真实系统采集并由使用者肉眼确认点亮。**完整实机证据见 [约 02:55–03:00 的 H69K 部署记录](router-h69k.md) 与第 6 节；最初无法跑路由器的记录保留在第 1–5 节作为历史。OpenWrt SDK 打包、重启持久化与 hotplug 动态触发仍未实测。

## 1. 驱动来源与逆向社会证据

- 原文 `C:\Users\LYC-SERVER\Downloads\35inchNEW.rar`，sha256 `10C7FFF3039A02DCB1EFC7DECCBBBFD4111EABDF6DE36879909723AA821608D4`；解压到 `analysis/rar-extracted/35inchNEW/`（101 个文件，无 C 源码）。
- 安装目录的 `cdc.inf` 是微软 usbser 模板：`Class=Ports`、匹配 `USB\Class_02&SubClass_02&Prot_01`（以及无 ProgIf 的变体），安装 `usbser.sys`。文档也说明 Win10 免装驱动、Win7 手动指向该目录。结论：Windows 侧是 USB CDC-ACM 虚拟串口，不是专有内核驱动。
- `UsbMonitor.exe` 为混淆的 .NET Framework 程序（AnyCPU/Amd64）。用 ILSpy 反编译到 `analysis/decompiled/`；采用方法重载签名、调用点、字段默认值与控件范围交叉确认语义。`ꪨ_.cs:1191-1201` 构造 `SerialPort`（115200/8/N/1、DTR+RTS、读超时 1000 ms），`_.cs:1693-1706` 在一个锁内整块 `Write(byte[],0,len)`；读线程只消费日志，不参与帧协议。
- 6 字节头（`ꪨ_.cs:1693-1809`）：把 a1..a4 四个 10 位字段拼为 40 位大端位域，再写 opcode。传入 16 字节数组的扩展命令只覆盖前 6 字节，后 10 字节原样为 body；只有 6 字节的命令不附加 body。像素缓冲来自 `_.cs:1807-2146` 的 GDI+ 16bpp RGB565 LockBits/Marshal.Copy，`usb_hid/StatuBar.cs` 与区域复制代码证明低字节在前、行优先、无行填充。
- 最终发送命令（与厂商方法逐一对应）：

| 用途 | opcode | 长度/字段 | 反编译依据 |
|---|---|---|---|
| 镜像 | 122 | 16B；body[0]=0 正常、1 镜像（其余 0） | 厂商 `ꪨ_.cs:1412` 的单 int 重载被 `꧶_.cs:3524` 的 삏() 按 mirrorMode 调用 |
| 方向/翻转 | 121 | 16B；body[0]=100+mode（横屏正常 102、翻转 103）；body[1..2] 宽、body[3..4] 高，大端；其余 0 | `ꪨ_.cs:1452-1491`、`꧶_.cs:3536-3654`，全局宽高 480×320 |
| 亮度 | 110 | 6B；头部 a1=原始 0..255（0x00..0xFF） | `꧶_.cs:3673` 됋()，调用点 `꧶_.cs:494` 传入 blkValue；`c.cs:17640` TrackBar Name=BlkBar、Max=255 |
| 矩形像素 | 197 | 6B 头 a1=x、a2=y、a3=x+w-1、a4=y+h-1（闭区间），Sleep(10 ms) 后发 w×h×2 字节 RGB565 LE | `ꪨ_.cs:1811-1903`、全屏 긢() `ꪨ_.cs:1588` |
| 其他 | 103/108/109/198/212 等 | 原程序另有局部块/控制命令；本项目不使用也不猜测语义 | 未进入成品协议路径 |

- 初始化：镜像 16B → 20 ms → 方向 16B → 500 ms → 亮度 6B → 10 ms。头与非 0 字段例：镜像 body[0]=0 的 16B 是 `00 00 00 00 00 7A`+10 个 0；横屏正常 16B 头 `00 00 00 00 00 79` 后 body `66 01 E0 01 40 00 00 00 00 00`；亮度 80%→204 是 `33 00 00 00 00 6E`；整屏头 `00 00 07 7D 3F C5`。字节级推导、原始调用链见 [protocol.md](protocol.md)。
- 限制：这是静态反编译 + 写入行为证据，没有 USB 总线抓包，也没有设备回读；厂商写方法不等待 ACK。对协议语义的置信度来自多个独立调用点/控件范围相互吻合。

## 2. 本机 USB 枚举（Windows 实物）

- `Get-PnpDevice -Class Ports`：Status OK，名称 `USB 串行设备 (COM3)`，InstanceId `USB\VID_1A86&PID_5722\USB35INCHIPSV2`；注册表 `HKLM\HARDWARE\DEVICEMAP\SERIALCOMM` 的 `\Device\USBSER000` = `COM3`。
- 该证据对应标准 CDC-ACM：OpenWrt 包依赖 `kmod-usb-acm`；`screen.c` 在 Linux 枚举 `/dev/ttyACM*`、`ttyUSB*`，沿 `/sys/class/tty/<tty>/device` 的上级读取 `idVendor/idProduct`，精确匹配 `1a86:5722` 优先，单独一个候选 ttyACM 时才退回尝试。Windows 的 auto 从 SERIALCOMM 取 COM 值，也在实物上验证成功（`panel ready on COM3`）。

### 真机发送日志（Windows 最终构建）

- `tests/output/hardware.err.txt`：`panel ready on COM3 (480x320, invert=0, mirror=0, brightness=80%)`、`preview written ...`、`frame sent (480x320, 307200 bytes)`；进程 exit 0。`tests/output/hardware.json` 是同一轮采样的全量指标（夹具数据，不是本机真实 CPU）：4 核约 62/22/87/5%、频率 1800/1500/2000/1200 MHz、WAN 约 1.2 MB/s RX、38.47°C、内存 28.55%、Top5 线程次序 nginx/netifd/irq/softirq/kworker。
- 默认 2 s 守护：真实 COM3，夹具持续产生计数；`tests/output/daemon-default2.out.jsonl` 在 11.74 s 实测窗口内输出 5 个有效周期，每周期 4 核 JSON、线程 Top5、WAN 速率为百万字节/秒量级；`daemon-default2.err.txt` 显示 `panel ready on COM3`，无发送/重连错误；两次检查进程均存活。
- 进程成本（PowerShell `Get-Process` 的 CPU 与内存）：3.6 s 时 CPU 累计 0.141 s，11.6 s 时 0.188 s；8.02 s 窗口增加 0.047 s，即单逻辑核约 0.59%，主机 16 个逻辑处理器时约整机 0.037%。WorkingSet 两次均 6,828,032 B（约 6.51 MiB），PrivateMemorySize 2,609,152 B（约 2.49 MiB）。这是 Windows 测试进程的数值，Linux 驻留量未测。
- **真实屏幕已由使用者肉眼确认点亮（2026-12-19，Asia/Shanghai）**：最终 Windows 构建的守护进程以 `--port auto --root <夹具> --interval 2.0 --iface wan --temp-source hwmon2/temp1_input --top 5 --brightness 80` 在真实 COM3 上持续送 307200 B 整屏帧；stderr 记录 `panel ready on COM3 (480x320, invert=0, mirror=0, brightness=80%)`。观察到 `panel ready` 后，我通过 `screen-lit-check-1` 请使用者看屏，使用者明确答复 **「已点亮，彩色监控仪表盘正常显示」**。这弥补了仅凭串口写入无法确认像素的限制；它是人工目视验收，**没有保存实拍照片、视频或像素采样，也没有逐像素/逐字段比对**。演示显示的是测试夹具的合成指标，不是这台 Windows 主机的真实负载。
- 在此之前使用者反馈「为什当前没有看到屏幕亮啊」；当时我的默认周期测量刚结束并主动停止了守护进程，检查确认没有 `turing-screen` 发送进程。重新启动最终守护后才进行上述观察，随后为不把假数据留在屏上，我停止了演示进程。屏幕在无发送进程时是否自动熄屏/保持最后画面未作为协议结论验证；持续运行的正式服务会每周期送新帧。
- 为实物对照曾尝试启动解压包里的 `UsbMonitor.exe`；在本次非交互启动下未获得可用的可视对照，因此目视验收针对本项目程序，不宣称验证了原厂程序的显示效果。该次 NFS 启动后来出现残留的 `UsbMonitor.exe`（PID 16984，进程启动时间 02:33:10）；从本会话的普通权限执行 `Stop-Process` 返回 `Access is denied`，未能终止。若它仍在运行，请在任务管理器中以有权限的会话结束它，以免以后占用串口；它没有被当作验证通过的原厂功能。

### 吞吐实测（解释刷新间隔）

| 场景（Windows，真实 COM3） | 观察 |
|---|---|
| `--once --json --preview ...`（不发送，interval 0.1） | 总进程墙钟约 1.07 s，含启动、PNG 编码 |
| `--once --json --interval 0.1 --send --port auto`，写块 65536 / 16384 / 4096 B | 总进程墙钟 3284 / 3192 / 3233 ms，无显著块大小收益 |
| 旧版单帧发送（协议同最终） | 稳定约 3.04–3.08 s 总墙钟；扣除采样 0.1 s、初始化约 0.53 s 与进程启动后，整屏 307200 B 传输约 1.4–1.6 s（约 0.2 MB/s） |
| 守护 `interval=0.5` 短测 | 4.8 s 内只有 2 个周期，说明亚秒目标会被阻塞写入限速；不会积压过期帧 |
| 守护 `interval=2.0` 最终版 | 11.74 s 内 5 个周期，与约 2 s 节拍相符（最后帧后立即终止测量，不推断亚毫秒抖动） |

因此 UCI 默认 `interval '2'`；`interval` 是期望间隔，不是硬实时保证。Windows 测得的 1.4–1.6 s 传输耗时不能直接外推到具体路由器，Linux USB 主机性能需在目标上实测。

## 3. 伪 `/proc`、`/sys` 夹具验证（同一套 C 代码，Windows 构建）

`tests/fixture_feed.mjs` 用 Node 原生执行，固定节拍（`Atomics.wait` + `performance.now()` 的真实 dt）按 HZ=100 累加 `/proc/stat` 的 jiffies、网卡计数器、线程 utime+stime，并生成 `/proc/uptime`、`/proc/meminfo`、`/proc/cpuinfo`、cpufreq、hwmon、thermal_zone、`/proc/<pid>/task/<tid>/stat`。它只替代输入文件，采集、解析、计算、字体栅格化、PNG、串口全是成品二进制。

夹具基准：4 核占用 62/23/87/5%，频率 1800/1500/2000/1200 MHz；WAN up/100 Mbps，每 100 ms RX/TX +125000/+25000 B（目标 1.25 MB/s、250 KB/s）；eth0 up/1000 Mbps +625000/+312500 B；br-lan up/1000 Mbps +500000/+50000 B；wlan0 down/未知链路；温度源共 6 个（hwmon0 coretemp 两路、hwmon1 cpu_thermal、hwmon2 tmp102、thermal_zone0 cpu-thermal、thermal_zone1 wifi-thermal）；MemTotal 251936 kB、MemAvailable 180000 kB；线程目标单核占比 nginx 85%、netifd 60%、irq/45-eth0 40%、ksoftirqd/2 20%、kworker/u8:2 10%、dropbear 3%。

| 用例（`tests/output/` 中同名 .json/.png/.err.txt） | 覆盖点 | 观察结果 |
|---|---|---|
| `default` | 4 核；iface wan；temp hwmon2/temp1_input；内存/线程开；top5；interval1.0 | exit0；四核约 62/23/87/6%，频率 1800/1500/2000/1200；WAN RX≈1.19 MB/s、TX≈239 kB/s；38.5°C；mem 28.55%；线程前五 nginx/netifd/irq/ksoftirqd/kworker。偏差来自夹具文件写入粒度与采样边界（小窗口最大约 7% 相对偏差） |
| `nomem_top8` | iface eth0；temp thermal_zone1；隐藏内存，显示 8 条（实际线程 6） | exit0；无线程/温区布局错位；eth0≈5.5/2.75 MB/s、温度约41°C；线程按序 nginx/netifd/irq/ksoftirqd/kworker/dropbear，双列左1–4右5–6；无内存卡片 |
| `nothreads` | iface br-lan；temp hwmon1/temp1_input；关线程 | exit0；JSON threads=[]；PNG 无 TOP THREADS 面板，CPU 全宽、三卡片；br-lan≈5.17/0.52 MB/s、约51°C |
| `minimal` | iface eth0；temp thermal_zone1；关内存、关线程 | exit0；两张卡片加 CPU；JSON 中 threads=[]（内存底层仍会采样到快照，但不画卡片） |
| `cores8` | FIXTURE_CORES=8；iface eth0；top5 | 8 个不同占用/频率逐项对应：45.13/1600、71.43/1400、100/2100、12.28/1100 等；双列清晰 |
| `cores16` | FIXTURE_CORES=16；iface wan；top3 | 16 项全部与目标对应（如第16项 80.0%/1250 MHz、第11项100%/2100 MHz）；四列两行紧凑布局可读 |
| `cores16_top8` | 同上 + eth0/thermal_zone0/内存开/线程 Top8 | 16 核 + 内存 + 6 条线程全部可见，不重叠；平均占用由全部 16 项计算 |
| `cores32_p0`, `cores32_p1` | FIXTURE_CORES=32；预览第 0 页、`--cpu-first 16` 第 1 页 | JSON ncpu=32/shown=32、含 32 项完整占用及频率，page_first=0 或16；PNG 标题 `1-16/32` 与 `17-32/32`，第二页 C16..C31 数值与夹具对应 |
| `cores20_p1` | FIXTURE_CORES=20；尾页只有 4 项 | JSON 20 项；PNG 标题 `17-20/20`，仅首行 C16..C19，卡片仍保持在固定位置无空白抖动 |
| `cores32_daemon.jsonl`, `cores20_daemon.jsonl` | 32/20 核、interval0.25、刻意无效端口测试软件循环 | 32 核 page_first 在 0/16 间轮换；20 核同样 0→16→0；每行 JSON 始终 32/20 项；故意打开的无效端口只报打不开，验证进程保持采样/渲染 |

以上预览均为 480×320 PNG（文件 461223 B，因为 PNG 使用无压缩 stored deflate）。已逐张查看默认、8核、16核、16核+Top8、32核两页、20核尾页，确认文字、百分比、频率、条形、卡片边界无重叠。夹具写 operstate 是原地截断再写，枚举那一瞬偶尔可能读到空值（`--list-ifaces` 中 br-lan STATE 偶发空白，auto 可能因此选 eth0）；这是夹具非原子写入的竞态，不是采集逻辑的读取错误，真实 sysfs 由内核提供原子值。

### UCI 与命令行语义

- `tests/output/uci-test.config`：iface br-lan、temp_source hwmon2/temp1_input、brightness65、interval1.0、show_memory0、show_threads1、top_n2；最终版重跑 `config.*` exit0，无 unknown option 警告，iface=br-lan、温度源 hwmon2、threads 恰 2 条；截图无内存卡片。
- 同一配置加命令行覆盖（iface wan、thermal_zone1、show-memory1、top5、interval0.8）得 `override.*`：iface=wan、thermal_zone1≈41°C、线程5条、显示内存卡片；不改写 UCI 文件。
- 显式不存在的 `--config` exit2 且 stderr 以 `cannot read config ...: No such file or directory` 说明原因；默认配置缺失则静默使用内置默认值。
- `--list-ifaces` 跳过 loopback，显示 NAME/STATE/LINK 并标 `*` 与 `auto ->`；`--list-temps` 实测列出 6 个候选的 id、当前摄氏度、chip/label 与 auto 选择。见 `tests/output/list-ifaces.txt`、`list-temps.txt`（夹具读数）。

## 4. 构建产物与可移植性检查

- Windows `build/win/turing-screen.exe`：Zig 0.17.1 `zig cc -target x86_64-windows-gnu -O2 -std=c11 -D_GNU_SOURCE -Wall -Wextra -Wno-unused-function -Wno-unused-parameter` 构建，exit0、无警告；`--version` 为 `turing-screen 1.0.0`；上述实物发送与守护均是该最终源码构建。
- 最终 Linux 交叉编译（同样开启 -Wall -Wextra，全部 exit0、无警告；每个目录的 `build.log` 为空）：

| 目标 triple | 最终字节数 | ELF 观察 |
|---|---|---|
| x86_64-linux-musl | 2798248 | ELF64 LE machine62，无 PT_INTERP/PT_DYNAMIC |
| aarch64-linux-musl | 2870936 | ELF64 LE machine183，无 PT_INTERP/PT_DYNAMIC |
| arm-linux-musleabihf | 2528588 | ELF32 LE machine40，硬浮点 EABI5，无 PT_INTERP/PT_DYNAMIC |
| mipsel-linux-musleabi | 2468488 | ELF32 LE machine8，无 PT_INTERP/PT_DYNAMIC |
| mips-linux-musleabi | 2476272 | ELF32 BE machine8，无 PT_INTERP/PT_DYNAMIC |

  这些是 musl 静态可执行文件（无解释器/动态段），由同一份最终源码构建。MIPS 使用 musleabi 软浮点 triple；`mipsel-linux-musl`/`mips-linux-musl` 在 Zig 0.17.1 不提供该 ABI 的 libc，因此没有采用。已校验 ELF 头但不是运行测试。最终构建的 SHA-256：x86_64 `35DA850B899F4230BDBAF341ED720729CAAA7D4029C48A033FEAECE94A19C31D`；aarch64 `72AF37DEF12D0C12ECC4A1E5920905333B01B254D3C0FC85E51C558FBEDBBD6A`；armv7hf `B2B9AA41922650F626CA0B9B1E5D9F1CF95673E6E1A57A1877A9AB91DBF1D43E`；mipsel `1D80780562C4EA73D4F6E20EBB9F2E9BCA2B0FC09A4B0C9F9BE1E8A56091C781`；mips `29E160444E86B975E17ED13DF4242A63358B67E86CB1DD5619DEBE6E5FAF75E0`。
- **当时未做，后续已有部分实机验证**：没有在 OpenWrt buildroot/SDK 里实际产出 ipk/apk，也没有用 opkg/apk 安装。后续 H69K 验证了 aarch64 静态二进制的 Linux termios 写屏、sysfs 识别、procd 启停/持续运行和真实采集（第 6 节）；其他架构、hotplug 动态触发、断电重启与日志轮转仍属未验证。对应脚本和包 Makefile 的语法/定义仍仅静态复核。

## 5. Windows 实物阶段的确认与当时待验证项（历史）

1. **Windows 阶段已完成（人工观察）**：最终守护运行时使用者确认 COM3 真实屏已点亮并正常显示彩色监控仪表盘。没有取得实拍图片或像素级对照；其他配置（`invert`、`mirror`、不同亮度、其他硬件修订）的实物效果未逐一确认。
2. 当时下一步：在 OpenWrt 上确认架构、枚举监控来源并用 SDK 产物实测；后续已在 H69K 手动部署完成 aarch64 运行验证（第 6 节），SDK 打包尚未实测。
3. 当时需确认路由器刷新耗时；H69K 的 `interval=2` 守护已持续显示，但未独立计时单帧耗时或最大刷新率，仍建议从默认 2 s 起用。

## 6. H69K / ImmortalWrt 真机部署验证（后续补充，2026-12-19）

详情、配置与回退命令见 [router-h69k.md](router-h69k.md)。本节记录验收所依据的实测结果：

- 目标 `192.168.2.1`，hostname `H69K`，`Linux H69K 6.18.66 aarch64`，ImmortalWrt SNAPSHOT `r0-fe797761`，`OPENWRT_ARCH=aarch64_generic`，4 核 RK3568。设备不用 SFTP，使用用户授权密码认证的 SSH 上传并校验；密码不落盘。
- USB：`lsusb` 为 `1a86:5722 QinHeng Electronics UsbMonitor`；`dmesg` 为 `cdc_acm 5-1:1.0: ttyACM0: USB ACM device`；sysfs 确认 `ttyACM0` 属于该设备，其他 ttyUSB0..6 属于 4G 模块，不能误用。原有 `cdc_acm` 已加载，无需改内核。
- 以 aarch64 静态 ELF（与第 4 节同一构建，2870936 B，SHA-256 `72AF37DEF12D0C12ECC4A1E5920905333B01B254D3C0FC85E51C558FBEDBBD6A`）手动放到 `/usr/bin/turing-screen`；init、UCI config、hotplug 与两份许可证安装到包定义对应的路径；`sh -n`、`uci show` 和安装前后 sha256 通过；`/etc/init.d/turing-screen enable` 建立 rc.d 链接。**没有生成/安装 apk/ipk，没有重启路由器、没有动态拔插。**
- 真实枚举（`tests/router/stage-enum.txt`）：`br-lan up 1000 Mbps`、`eth1 up 1000`、`WLAN-2.4G/5G up`、`eth0 down`、`eth2 down`、`eth3 unknown`（4G 默认路由出口）；温度 `hwmon0/temp1_input=cpu_thermal`、`hwmon1= gpu_thermal`、`hwmon3/4=mt7915_phy0/1`、thermal_zone cpu/gpu。启发式 auto 当时选 WLAN-5G；部署因此显式选定 `iface=br-lan`、`temp_source=hwmon0/temp1_input`、`top_n=5`、`show_memory=1`、`show_threads=1`、`interval=2`、`brightness=80`、`port=auto`。
- 真实 dry-run（未向屏写）：H69K、4 核利用率约 `3.00/3.92/1.98/1.00%`、全部 816 MHz；br-lan RX/TX `151.2/53.3 B/s`，link 1000 Mbps；CPU 温度 44.375°C；内存 used 261168 kB / total 4026932 kB（6.49%）；Top 5 线程来自真实 `/proc`。由设备取回的 `tests/router/router-preview.png` 经查看布局正常，无夹具数据。
- 服务启动后日志：`loaded config /etc/config/turing-screen` → `starting monitor loop (iface=br-lan temp=hwmon0/temp1_input interval=2.00s)` → `panel ready on /dev/ttyACM0 (480x320, invert=0, mirror=0, brightness=80%)`。procd：`running=true`, `pid=19658`, `respawn_count=0`；进程 fd 3 → `/dev/ttyACM0`，唯一线程 sleeping，VmRSS=2432 kB。5 秒后复查仍同一 PID，服务 running；utime/stime 从 31/83 增到 35/90 ticks，voluntary context switches 8337→9561。该内核无 `/proc/<pid>/io`，守护不逐帧记日志，因此未测量帧数/wchar 或单帧耗时；以上不是 USB 抓包。
- 使用者通过会话问答确认 H69K 真实屏「正常显示彩色监控仪表盘」。这是人工目视确认，无屏摄/逐像素对照；比早期 Windows 实物验证更接近最终使用路径。部署后再次从设备真实 `/proc` 干跑（不打开 tty）得到: 4 核约 `6.00/1.98/3.00/3.00%` 全 816 MHz、br-lan RX/TX `130.6/85.1 B/s`、44.375°C、内存 6.56%、Top 5 中有 turing-screen 自身进程（约 2% 单核），与守护同时在运行一致。
- 最终仍保留的限制：没有 SDK 打包/包管理器安装测试；其它四个预编译架构未在相应设备上运行；无断电开机、配置 reload、hotplug 动态触发、长时间稳定性或日志轮转测试。部署保留运行中的 procd 服务；OpenWrt 设备本身未改其它系统配置。

