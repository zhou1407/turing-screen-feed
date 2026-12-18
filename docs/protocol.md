# 图灵智显 3.5 寸（35inchNEW）协议与驱动原理

本文记录从压缩包内 Windows 程序还原出的 USB 通信协议，以及本项目中对应的实现。所有 opcode/字节布局均来自反编译源码与实际 USB 枚举结果，不依赖 Windows 运行时。

## 1. 结论：这是 USB CDC-ACM 串口屏，不是自定义内核驱动

- 原始材料：[UsbMonitor.exe](../analysis/rar-extracted/35inchNEW/UsbMonitor.exe) 是混淆过的 .NET Framework 4.5 WinForms 程序（程序集名 usb_hid），负责采集/绘制并通过串口把位图发给屏幕；[cdc.inf](../analysis/rar-extracted/35inchNEW/驱动程序/usbser/cdc.inf) 是微软自带的 `usbser.inf`（Class=Ports，安装 `usbser.sys`），匹配 `USB\Class_02&SubClass_02&Prot_01` 及其子集，即标准 USB CDC ACM。
- 原始[驱动安装教程](../analysis/rar-extracted/35inchNEW/驱动安装教程.txt)写明 Win10 无需额外驱动；Win7 才需要把设备管理器里带黄色问号的副屏手动指向 `驱动程序` 目录。
- 本机实测 PnP InstanceId 为 `USB\VID_1A86&PID_5722\USB35INCHIPSV2`，Windows 串口号 COM3（`HKLM\HARDWARE\DEVICEMAP\SERIALCOMM` → `\Device\USBSER000`）。VID:PID = **1a86:5722**（沁恒 USB 设备，产品字符串为图灵屏）。
- 因此 OpenWrt 侧只需标准内核模块 `kmod-usb-acm`（cdc_acm），它会创建 `/dev/ttyACM0`（编号可能不同）。真正的“驱动”是用户态程序：打开该 tty，按下面协议发送初始化命令与 480×320 RGB565 帧。
- 交叉印证（Linux 社区实现）：[thomasteoh/ch340disp](https://github.com/thomasteoh/ch340disp) 写明这些屏在 Linux 以 VID 0x1A86 / PID 0x5722 枚举并由 cdc_acm 驱动；[sparkometer](https://pypi.org/project/sparkometer/) 写明 UsbMonitor 1a86:5722、CDC-ACM、RGB565 little-endian。本项目协议以反编译为准，社区资料只作旁证。

## 2. 还原方法

1. `tar.exe -xf 35inchNEW.rar --options hdrcharset=CP936` 解出 101 个文件（约 41 MB，无源码，只有 exe/dll/主题位图/字体/data）。
2. 用 ilspycmd 11.3.0.10298 反编译：`ilspycmd -p -o analysis/decompiled .../UsbMonitor.exe`，得到 `analysis/decompiled` 下的 C#。类名/成员名是 Unicode 混淆名（如 `ꪨ_`、`꧶_`），但控制流和字节数组可直接阅读。
3. 按“串口写入 → 命令打包 → 帧缓冲 → 主控制器调用点”的顺序跟踪，得到完整的最小可用命令集。本文引用行号对应该反编译输出。

关键代码地图：

| 位置 | 作用 |
|---|---|
| [ꪨ_.cs:1191–1201](../analysis/decompiled/ꪨ_.cs) | `new SerialPort(...) { DtrEnable=true, RtsEnable=true, ReadTimeout=1000, BaudRate=115200, DataBits=8, StopBits=One, Parity=None }`，随后 `Open()` |
| [_.cs:1693–1808](../analysis/decompiled/_.cs) | 底层 `ꪨ(byte[] data, bool)`：Monitor 锁内 `꼭().Write(A_0,0,A_0.Length)` 整块写；6 字节头/16 字节命令的打包就在其重载 [ꪨ_.cs:1739–1746](../analysis/decompiled/ꪨ_.cs) |
| [ꪨ_.cs:1412–1450](../analysis/decompiled/ꪨ_.cs) | `ꪨ(int)`：16 字节命令，opcode **122**，body[0]=0/1；由镜像开关调用 |
| [ꪨ_.cs:1452–1491](../analysis/decompiled/ꪨ_.cs) | `ꪨ(int mode,int w,int h)`：16 字节命令，opcode **121**，方向/分辨率 |
| [꧶_.cs:3524–3671](../analysis/decompiled/꧶_.cs) | 厂商 `삏()`：先根据 `mirrorMode` 发 122，再据 `invertLcd` 选择 arg=2 或 3 发 121(W,H) |
| [꧶_.cs:3673–3694](../analysis/decompiled/꧶_.cs) | 厂商 `됋(int)`：`뗈().ꪨ(110, A_0, 0, 0, 0)`，opcode **110**，值在头部字段 a1 |
| [c.cs:15375–15376](../analysis/decompiled/c.cs)、[c.cs:17640–17646](../analysis/decompiled/c.cs) | 亮度滑块 `BlkBar`（Maximum=255）滚动：`blkValue = 뫿.Value; controller.됋(blkValue)`，证明 opcode 110 是亮度 |
| [꧶_.cs:319,333,494–495](../analysis/decompiled/꧶_.cs) | 厂商启动流程：等待 → `Task.Delay(500)` → `됋(blkValue)` 设亮度 → `긢()` 送全屏 |
| [_.cs:1807–2146](../analysis/decompiled/_.cs) | `_AA4F` 位图缓冲：`LockBits(..., Format16bppRgb565)` + `Marshal.Copy`；共 480×320×2 字节 |
| [StatuBar.cs](../analysis/decompiled/usb_hid/StatuBar.cs) | 绘制像素时按 RGB565 装入缓冲区，进一步确认像素格式 |
| [ꪨ_.cs:1811–1924](../analysis/decompiled/ꪨ_.cs) | 位图传输：opcode 197 矩形头 + 原始像素（198 为不带延时的变体） |

## 3. 串口参数

- 115200 baud，8 数据位，1 停止位，无校验，无软/硬流控。
- DTR=1，RTS=1（原软件 DtrEnable/RtsEnable）。Linux 用 `termios` raw 模式设置，并通过 `TIOCMBIS` 拉高 DTR/RTS；Windows 用 DCB + `EscapeCommFunction`。
- 设备是 USB CDC，307200 字节一帧实际以 USB 批量传输送达，耗时远小于 115200 波特率计算的串口时长（本机实测含采样/初始化整条命令约 3.5 秒，其中 0.5 秒为协议等待）。

## 4. 命令头：40 位位域 + 1 字节 opcode

底层打包函数（[ꪨ_.cs:1740–1746](../analysis/decompiled/ꪨ_.cs)）把 4 个参数 a1..a4 各取 10 位，拼成 40 位，再后接 opcode。等价写法：

```text
bits = (a1 << 30) | (a2 << 20) | (a3 << 10) | a4
p[0] = a1 >> 2
p[1] = ((a1 & 3) << 6) + (a2 >> 4)
p[2] = ((a2 & 0xF) << 4) + (a3 >> 6)
p[3] = ((a3 & 0x3F) << 2) + (a4 >> 8)
p[4] = a4 & 0xFF
p[5] = opcode
```

即 6 字节头是 40 位位域的大端表示。不同 opcode 的参数含义不同：有的把数值放在 a1，有的把四个参数都当坐标。部分命令在这 6 字节后还有 10 字节 body（共 16 字节）；body 从缓冲区下标 6 开始。

### 4.1 实际使用的命令

| opcode（十/十六进制） | 长度 | 参数/布局 | 含义 | 依据 |
|---|---|---|---|---|
| 122 / 0x7A | 16 B | 头 6 B 参数全 0；body[0]=0 正常，1 镜像；body[1..9]=0 | 屏幕镜像（厂商 `mirrorMode`） | ꪨ_.cs:1412–1450；꧶_.cs:3581/3606 |
| 121 / 0x79 | 16 B | body[0]=100+mode（2=横屏正常，3=invertLcd/翻转）；body[1..2]=宽 大端；body[3..4]=高 大端；其余 0 | 方向、扫描翻转、分辨率 480×320 | ꪨ_.cs:1452–1491；꧶_.cs:3547–3654 |
| 110 / 0x6E | 6 B | 头部 a1=0..255；a2..a4=0 | 背光亮度（原滑块 0..255） | ꧶_.cs:3673–3693；c.cs:15375–15376、17640–17646 |
| 197 / 0xC5 | 6 B + 像素 | a1=x0, a2=y0, a3=x1, a4=y1，**闭区间**；随后等待 10 ms 再整块写像素 | 矩形图像更新（原程序所有局部刷新/全屏都走这里） | ꪨ_.cs:1811–1902（1895 发矩形头）；ꪨ_.cs:1588–1610 的 `긢()` 调 `ꪨ(buf,0,0,480,320,10)` |
| 198 / 0xC6 | 6 B + 像素 | 坐标同上，无 10 ms 延时 | 另一种带像素的图像写入路径，本项目未用 | ꪨ_.cs:1904–1924 |

还有厂商程序中零散使用的 101、103、108、109、130、131、212 等命令，其语义没有像上述命令一样被调用链明确证实，本项目**不发送**它们（避免把屏置于未知状态）。

注意：早期把 122 误当亮度的推测已排除——`ꪨ(int)` 的唯一调用点是厂商镜像分支传入 `mirrorMode`（0/1），而亮度滑块滚动明确走到 `됋(int)` → opcode 110 的头部 a1。

### 4.2 本程序初始化字节（默认：不镜像、横屏、亮度 80%）

亮度 80% → 原始值 `(80*255+50)/100 = 204`。依次发送：

```text
1) 00 00 00 00 00 7A  00 00 00 00 00 00 00 00 00 00   镜像=0, opcode 122, 共16字节
    若 mirror=1 则下标6 为 01。
2) 00 00 00 00 00 79  66 01 E0 01 40 00 00 00 00 00   opcode 121, body[0]=102(0x66), W=480, H=320
    若 invert=1 则 body[0]=103(0x67)。
   （等待 500 ms）
3) 33 00 00 00 00 6E                               opcode 110, a1=204 -> 33 00..., 共6字节
4) 00 00 07 7D 3F C5                               opcode 197, x0=0,y0=0,x1=479(0x1DF),y1=319(0x13F)
   （等待 10 ms）
5) 307200 字节 RGB565 像素（接在 4) 头部之后，同一次连接里顺序写出）
```

如果 invert 后画面仍方向不对，可交换 invert/mirror 组合（见配置说明）；我们的程序只用到上述有明确调用链的命令。

## 5. 帧格式：480×320、RGB565、逐行小端

- 本程序按横屏 480 宽 × 320 高渲染。每像素 16 位 `RGB565`：

```text
value = ((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3)
字节顺序：先低字节 (value & 0xFF)，后高字节 (value >> 8)
```

- 例如纯红 (255,0,0) → 0xF800 → 字节 `00 F8`；纯绿 (0,255,0) → 0x07E0 → `E0 07`。
- 行优先、自上而下，每行 480×2=960 字节，无行填充；整帧 307200 字节。原程序把 GDI+ `Format16bppRgb565` 位图的 Scan0 按 stride `W*2` 原字节拷出并原样发送；Windows 为小端，所以线上为小端 565。
- 本项目的 `ts_screen_send_frame()` 用显式拆字节（`tx[2i]=v&0xFF; tx[2i+1]=v>>8`）而不是直接 memcpy，因此在大端 MIPS 目标上也能生成正确字节序。
- 原程序用 GDI+/WinForms 把主题与数据绘制到 `Bitmap` 再局部刷新（197 + 区域）；本项目不依赖 .NET/GDI，改用纯 C11 软件渲染：stb_truetype 把内置的 Rajdhani/JetBrains Mono 字体栅格化，直接写一块 480×320 的 `uint16_t` 帧缓冲。首帧/重连发整屏197；v1.2 默认随后用同一197命令只发变化矩形（见[增量刷新](release-1.2.md#5-增量刷新实现与真机数据)），`--delta 0` 可始终整屏。实现不同但发送语义相同。

## 6. 原软件启动/刷新流程 vs 本项目

原软件（[꧶_.cs:300–500](../analysis/decompiled/꧶_.cs)）：列出串口 → 打开（115200 8N1，DTR/RTS）→ 等待设备 → `삏()` 发镜像/方向命令 → `Task.Delay(500)` → `됋(blkValue)` 发亮度 → `긢()` 发首帧 → 定时采集并刷新。

本项目 `turing-screen`：

1. 打开 `port`（auto：优先 sysfs 中 VID/PID=1a86:5722 的 ttyACM/ttyUSB；Windows 用注册表 SERIALCOMM）；
2. `ts_screen_init()`：发 opcode122（mirror）→ 20 ms → opcode121（方向/480×320）→ 500 ms → opcode110（亮度），与原厂商初始化语义一致；
3. 采集指标并渲染；首帧前先做一次不计入显示的基线采样，等待 `min(interval,1s)` 再第二次采样，才能得到 CPU/线程增量与网卡速率；
4. 首帧发 opcode197 头 → 10 ms → 307200 字节整帧；守护模式随后默认（v1.2 `delta=1`）将新旧帧按小块比较，每个变化矩形重发 opcode197 头 → 10 ms → 该矩形紧凑像素，整屏是首个/回退路径，每 `interval` 秒重复第3–4步；
5. 守护模式打开失败 3 s 后重试，写入失败则关闭 tty，2 s 后重连；`/etc/hotplug.d/tty` 另外在 tty 新增时重启服务。

## 7. 指标数据来源（Linux / OpenWrt）

| 显示项 | /proc 或 /sys 数据源 | 计算 |
|---|---|---|
| 每核心占用% | `/proc/stat` 的 `cpu0..N` 前 8 个时间字段 | `total=sum(v[0..7])`, `idle_all=idle+iowait`；两次采样 `100*(Δt-Δidle)/Δt`，夹在 0..100；第一次为 0 |
| 每核心频率 MHz | 每核 `cpufreq/scaling_cur_freq`（kHz/1000）；否则 `cpuinfo_cur_freq`；否则 `/proc/cpuinfo` 的 `cpu MHz` | 没有 cpufreq/频率信息时显示未知 |
| 网口实时速率 | `/sys/class/net/<iface>/statistics/{rx,tx}_bytes` | 两次采样字节差/实际经过秒数；计数器变小视为重置不加负值 |
| 网口链路速率/状态 | 同目录 `speed`、`operstate` | speed>0 且合理才显示 Mbps，否则未知/—；up/未知/down |
| 温度 | `/sys/class/hwmon/hwmonN/tempM_input` 与 `/sys/class/thermal/thermal_zoneN/temp` | 毫摄氏度/1000；hwmon 优先，结合芯片名/label 给 auto 打分；可由 `--list-temps` 查 id 后手选 |
| 内存 | `/proc/meminfo` | `MemTotal`；优先 `MemAvailable`，缺失则 `MemFree+Buffers+Cached`；used=total-available |
| Top 线程 | `/proc/<pid>/task/<tid>/stat` | 括号内为 comm，括号后第 11/12 个 token 是 utime/stime；`pct=Δticks/sysconf(_SC_CLK_TCK)/Δt*100`，**100%=占满一个逻辑核**，多线程合计可能超 100%；按 tid 对齐上次采样后降序取 top_n |

CPU 总览 AVG 是该页所示核心占用百分比的算术平均。`ncpu` 为 `/proc/stat` 中实际看到的逻辑核数；v1.2 为保住放大字号，界面每帧最多显示 4 个逻辑核，更多核由守护按 C0–C3、C4–C7…轮页，标题显示当前范围和总数（如 `5-8/8`）。JSON `cores` 始终含全部有效核（最多64），`page_first` 为本帧起始核；一次预览默认第0页。多温度选择最多同时4项，短名规则和回退见[发布说明](release-1.2.md)。

## 8. 本项目源码对应

- `openwrt/package/turing-screen/src/screen.c`：termios/Win32 COM 串口、auto 端口探测、命令打包 `pack_header`、初始化、RGB565 字节序转换与整帧/矩形发送；`ts_diff_rects`/`ts_screen_send_diff` 实现脏块规划与变化矩形重发。
- `metrics.c`：Linux 指标采集、接口/温度枚举、速率、内存、线程 Top N。
- `render.c` + `font_data.h` + `stb_truetype.h`：无依赖 480×320 软件渲染与内嵌字体。
- `png.c`、`config.c`、`util.c`、`main.c`：PNG 预览、UCI 多温和增量选项解析、跨平台时间/字符串工具、CLI 与守护循环。LuCI 为 `files/luci/*.js` + `files/turing-screen-ctl`。

证据边界：协议来自反编译静态还原；本机 COM3 上 `--once --send` 与守护送帧均报告发送成功。2026-12-19 守护运行期间，使用者肉眼确认真实屏幕正常显示彩色监控仪表盘；这是人工目视验收，未做总线抓包、设备回读或截图逐像素比对（见 [verification.md](verification.md)）。
