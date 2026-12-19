# turing-screen 4.0.0 正式发布说明

日期：2026-12-19。版本 `turing-screen 4.0.0`，由 DeepSeek 设计、实现、部署与验证。预览依据源见 [preview-v4.md](preview-v4.md)；本文件记录用户采用后的正式合并、最终测试、H69K 部署、真实 LuCI 验证、目视确认、产物与回退。

## 1. 用户确认与交付结果

- 用户看过轮转预览后选择 **adopt**（“采用这版，部署到 H69K 并发布”）。
- 用户最后目视 H69K：选择 **v4-ok**：“正常：0°横向，四核同屏、六温度清楚，右上时间是当前北京时间（不再显示 UTC）”。
- H69K 最终保持 **rotation=0**（原本横向摆放），应用 v4.0.0 运行；其余原有设置（六温、br-lan、0.5 s、80%亮度、delta、内存/磁盘）不变。测试期间真实 LuCI 还依次切到 90/180/270 并恢复 0。
- 归档：`dist/turing-screen-4.0.0.tar.gz`；公开 feed 更新到 `https://github.com/zhou1407/turing-screen-feed`；签名/发布回执见 `dist/github-publish-receipt.json`（生成后更新）。

## 2. 正式功能

### 2.1 四向软件旋转

`ts_config.rotation`（UCI `rotation`，CLI `--rotation`）仅接受 0/90/180/270；默认0。表示屏幕**顺时针物理安装转角**。

| rotation | 逻辑画布与输出预览 | 实际发给控制器的 raw |
|---|---|---|
| 0 | 480×320横向，保持v3模板 | 同逻辑 |
| 90 | 320×480原生竖屏 | 逻辑逆时针90°（补偿屏顺时针安装） |
| 180 | 480×320横向重绘，逻辑图仍正向 | 逻辑旋转180° |
| 270 | 320×480原生竖屏 | 逻辑顺时针90°（补偿屏顺时针安装270°） |

新增 API：`ts_view_dimensions(int rotation,int *w,int *h)`、`ts_render_view(uint16_t*,const ts_snapshot*,const ts_config*,long long)`, `ts_rotate_to_panel(dst,view,w,h,rotation)`；旧的横向入口保留并委托 rotation0。所有绘图坐标使用运行时 g_fb_w/g_fb_h。raw 固定480×320×2字节，`ts_screen_send_frame` 与 `ts_diff_rects`/`ts_screen_send_diff` 继续使用已验证的197矩形协议和增量变换。未改 opcode121/122/110初始化，不依赖未经确认的硬件旋转寄存器。

新增 CLI `--preview-raw FILE.png` 可看设备面朝向的480×320帧；`--preview` 给用户正向逻辑PNG。JSON 增加 `rotation`,`view_width`,`view_height`。LuCI 增加 `#ts-rotation` 四选项、方向徽标、竖屏样式和动态 natural 尺寸；每次保存 `uci.set rotation` → `uci.save` → `uci.apply`，procd config trigger 重启自己的服务一次。

### 2.2 原生竖屏排版

- 表头两行：主机名与右侧本地时间第一行，UP第二行；无时区文字。
- CPU 全部核同屏，模板：1核1列1行、2核1列2行、3–4核2×2、5–6核2×3、7–8核2×4。1/2核用大字及完整 `GHz`，3–8核按密度调整字级；每核仍仅一根按负载着色的比例占用条和目标/原始频率数字；不分页、不轮换。
- 温度：1个hero、2个并排大字、3–4个2列网格（奇数末项居中）、5–6个2列3行；1–6均可同时显示。
- 内存/磁盘并排两张柱条卡；网卡在底部以高卡显示 RX/TX；任一状态卡关闭时其余元素使用释放的空间。安全回退仍保留：无sensor显示灰 `NO TEMP`/`--`，无文件系统显示灰色 `--`，无效温度回退auto，最多6温按顺序取前6并告警。

### 2.3 OpenWrt 本地时间

根因：H69K 的 `/etc/TZ`= `CST-8`，但旧守护无 `TZ` 环境；旧 v3 的 musl `localtime` 因而按 UTC 输出（约差8小时）。修复：每次 `draw_header` 调 `sync_router_tz()`，POSIX 优先读 `TS_TZ_FILE`（仅测试）否则 `/etc/TZ`，去换行 `setenv("TZ",…)` + `tzset()`；Windows `_putenv_s`/`_tzset`。仍然只是 `time(NULL)` → `localtime` → `strftime("%H:%M:%S")`，直接跟随经 NTP 校准的系统实时钟；没有额外时区偏移、时区后缀、硬编码 CST。

## 3. 正式源码、构建与测试

正式源码在 `openwrt/package/turing-screen/`。与v3相比修改 `src/{ts.h,config.c,render.c,main.c}`、`files/luci/turing-screen-control.js`、`files/turing-screen.config`、`tests/test_tz.c` 由预览候选并入；`metrics.c/screen.c/png.c/util.c/stb_truetype.h/font_data.h/init/hotplug/ctl/ACL/menu` 保持v3。正式版本字符串已改 `TS_VERSION="4.0.0"`、`PKG_VERSION:=4.0.0`；无 preview 后缀。正式 JS 44148B，`node --check` 通过，SHA-256 `33173cae5f7f5f4ede87aaaf21fc943bcb822e86c1f0e1ec380266db409697d5`。

全部目标 Zig 0.17.1 构建 exit0、warnings 0：

| 产物 | 字节 | SHA-256 |
|---|---:|---|
| Windows x86_64 验证 exe | 1097728 | `b7a654bf5441a995c19691fa1b2fd05cddcc0b9d45c9385a6a0479de34a52f54` |
| Linux x86_64 musl | 2976424 | `594d38fd9ea97468e6caab9af5d07bd9a175aba7e02f34501bd67b91fe3779ec` |
| Linux aarch64 musl（H69K） | 3054936 | `a6cd97203d595c7bfd4b8214a10faaba58cb41806325d570c670cf48951ffe7b` |
| Linux armv7 musleabihf | 2695908 | `ef25978280103704c220cefa9e00b18dfb687084b15046821ae60686631ddf0d` |
| Linux mipsel musleabi | 2637516 | `c44ab9304689e393f172ec2dcda5ba882c0e52f74c4d4c2ed936a33ed3bd7ae8` |
| Linux mips musleabi 大端 | 2645392 | `6bdf1327db17c23f703e859da43be04609bf8c711a230dcd5db1a6188ebbd565` |

构建汇总 `build/v4-build-summary.json`；ELF检查 `build/v4-elf-check.txt`：五Linux均ET_EXEC静态musl、无PT_INTERP/PT_DYNAMIC，类/端序/机器正确。没有实际运行OpenWrt完整SDK打包。

最终证据在 `tests/output-v4-final/`：

- `assertions.txt`：**74 PASS / 0 FAIL**，覆盖 `rot-{0,90,180,270}` JSON rotation/view尺寸、4张逻辑PNG（0/180 480×320，90/270 320×480）与raw 480×320、1/2/4/6/8核竖屏（频[1800,1500,2000,1200,1600,1400,2100,1100]MHz，各核usage与夹具目标允许采样时基偏差≤5百分点）、六温顺序/短名/读数、`portrait-temp1..5`、内存/磁盘/网卡行为、无sensor/磁盘安全回退摘要、UCI rotation合法/非法/legacy/CLI。usage微小偏差为合成夹具写文件节拍，非解析错误，频率精确。
- `threshold-checks.txt`：42 PASS，精确负载颜色阈值、条长比例、0%无填色、39.6/79.6显示舍入不改颜色、条下无彩色第二轨。`boundary-8-core.png`为合成直接快照。
- `delta-render-test.txt`：`DELTA TEST PASSED`，300轮随机脏矩形几何 + 实际渲染帧的增量测试。
- `tz-checks.txt`：固定epoch1797659599：CST-8→13:53:19、UTC0→05:53:19、EST5EDT冬→00:53:19、同进程切回CST-8→13:53:19；**4 PASS**。`tz-cst8.txt`、tz-utc.txt、tz-est.txt为输入。
- `rotation-pixel-checks.txt`：Pillow独立解码，raw逆变换到逻辑图：rot0 identity、rot180 180°、rot90逆时针90、rot270顺时针90，四者三通道 **mismatch=0**。
- 生成的视觉检查包括 `portrait-core{1,2,4,6,8}.png`、`portrait-temp1..5.png`、`portrait-four-{nostats,memonly,diskonly}.png`、rot四角度/raw、cfg/cli回退输出；逐张读了关键密集图（8核竖屏+六温、5温、1/2/4/6核、仅内存/仅磁盘/无状态卡）未见重叠裁切。

`tests/output-v4-preview/`是冻结的候选预览证据（含旧候选构建/当时72断言），保留作对比；正式交付结论以 `output-v4-final` 为准。

## 4. H69K 部署与真实 LuCI

设备 ImmortalWrt SNAPSHOT r0-fe797761，RK3568 ARMv8 aarch64 4核，Linux 6.18.66，USB `1a86:5722`→`/dev/ttyACM0`；`/etc/TZ=CST-8`，日期命令 `CST +0800`。

### 4.1 安装与备份

- 已备份 v3 到设备 `/root/ts-v4.0.0-backup/`：turing-screen（v3二进制）、turing-screen.config、turing-screen-control.js、turing-screen-ctl、turing-screen.init、tty-20-turing-screen、usb-20-turing-screen。此前 v3、v2、v1 备份仍在。
- 上传最终 aarch64 与正式 JS 到 `/tmp/ts-v4-release-stage/`，校验 SHA-256 后原子替换 `/usr/bin/turing-screen` 和 `/www/luci-static/resources/view/turing-screen/control.js`。未动 init/ctl/hotplug/ACL/menu，因为它们与已验证 v3 相同。
- UCI 只增加 `rotation='0'` 并 commit；保留 enabled1、br-lan、六温 hwmon0/hwmon1/hwmon3/hwmon4/thermal_zone0/thermal_zone1、brightness80、interval0.5、delta1、show_memory1、show_disk1、diskauto。`rpcd reload` 与仅自己的 `/etc/init.d/turing-screen restart`。
- 部署后：二进制 SHA-256 `a6cd9720…1ffe7b`，JS `33173cae…697d5`，配置 `c771cbfc0acd0b7dcf9f65c927c40827280aac9e7f0e6f8c87e7f49f44f70983`。日志：`starting on /dev/ttyACM0 (USB 1a86:5722)`、`starting monitor loop (... disk=auto rotation=0 interval=0.500s)`、`panel ready on /dev/ttyACM0 (480x320, invert=0, mirror=0, brightness=80%)`。输出 [deploy-output.txt](../tests/router-v4/deploy-output.txt)。

### 4.2 真实 Edge LuCI 四个角度往返

真实登录 `http://192.168.2.1/cgi-bin/luci/admin/services/turing-screen`，用页面真实下拉和“保存并应用”按钮（无注入/无直接改UCI用于正式流程；正式流程开始前以UCI重置到0便于记录完整往返）：

| 页面选择 | 应用后新 PID | 页面徽标 | 预览 naturalWidth×Height | reload后 | 应用操作耗时 |
|---|---:|---|---|---|---:|
| 0（初始） | 4913 | 000° · 480×320 | 480×320 | — | — |
| 90 | 5379 | 090° · 320×480 | 320×480，is-portrait | rotation90、PID5379、320×480 | 3.20s |
| 180 | 5849 | 180° · 480×320 | 480×320 | rotation180、PID5849、480×320 | 3.06s |
| 270 | 6394 | 270° · 320×480 | 320×480，is-portrait | rotation270、PID6394、320×480 | 3.08s |
| 0 | 6870 | 000° · 480×320 | 480×320 | rotation0、PID6870、480×320 | 3.06s |

每次页面消息显示“已保存并应用 · 新进程 PID … 正在驱动 /dev/ttyACM0”；reload后六温全保留、iface br-lan、interval0.5、brightness80、showmem/showdisk/delta/enabled均true、disk auto；页面错误console/page errors `[]`。真实截图：[初始](images/v4-final-luci-initial.png)、[90](images/v4-final-luci-r90.png)、[180](images/v4-final-luci-r180.png)、[270](images/v4-final-luci-r270.png)、[最终](images/v4-final-luci.png)。完整记录 [luci-e2e.txt](../tests/router-v4/luci-e2e.txt)。

最终状态复查（用户确认后）：PID6870 运行、fd→/dev/ttyACM0、2线程、RSS约5020kB；`frames=178, steady_samples=32, avg_refresh_ms=140.237, min_refresh_ms=74.204, max_refresh_ms=215.956, last_refresh_ms=114.720, full_frames=1, avg_full_refresh_ms=1780.648, interval_ms=500, offset_ms=250, measured=1`。页面实测下限显示约0.145s。最终配置及预览 [final-state-confirmed.txt](../tests/router-v4/final-state-confirmed.txt)。

### 4.3 真实数据预览、时间与目视

- 最终 deployed 守护的真实干跑预览 [h69k-v4-final.png](../tests/router-v4/h69k-v4-final.png)，480×320，SHA-256 `e7c8272885d0cc82d93cf3e6514412ca55e157946fefe62c460bc38af50eac6e`：H69K 4核、温度源真实值 CPU43/GPU41/WiFi0 43/WiFi1 43/CPU TZ43/GPU TZ41°C，MEM8%、DISK/overlay15%、NETbr-lan1000M，顶部显示14:26:43即北京时间。
- 预览候选阶段只读 staged aarch64 预览也读了真实四角度（未改生产）：tests/router-v4/h69k-rot-{0,90,180,270}.png（SHA-256分别 61e6be32…、737704e5…、edeea39e…、b4cdb8f2…）；时钟14:05:00/01/02/02，与路由器date 14:05 CST +0800一致；`/etc/TZ=CST-8`，`ubus system info` localtime−unixtime=28800s；日志输出rotation。真实图见[0°横屏](images/v4-h69k-rot-0.png)、[90°竖屏](images/v4-h69k-rot-90.png)；JSON详见 [router-v4-dryrun-detail.txt](../tests/router-v4-dryrun-detail.txt)。
- **最终用户目视**：回复“正常：0°横向，四核同屏、六温度清楚，右上时间是当前北京时间（不再显示 UTC）”。这是用户最终实物观感确认；90/180/270的中间切换由真实LuCI/预览/守护重启证据验证，未要求用户在每一侧置角度另行目视。系统直接使用路由器NTP实时钟，不存手调时间。

## 5. 回退

如新版本出现异常，在 H69K 上（用你自己的SSH会话）可恢复v3：`/etc/init.d/turing-screen stop`，把 `/root/ts-v4.0.0-backup/turing-screen` 复制回 `/usr/bin/turing-screen`、`turing-screen-control.js` 回到 `/www/luci-static/resources/view/turing-screen/control.js`、`turing-screen.config` 回 `/etc/config/turing-screen`，chmod755/644，`/etc/init.d/rpcd reload`，`/etc/init.d/turing-screen start`。旧v3二进制SHA-256 c79a0bfa…18309，旧配置0875bbe0…51b3，旧JS99350c52…36e0f。更早备份/root/ts-v3.0.0-backup等可回v2；回退不改变USB硬件。

## 6. 限制

- v4在真实H69K运行并对最终横向0°取得用户目视确认；候选竖屏/倒置预览来自真实H69K离屏渲染，但未物理挪动屏体、未相机逐像素比较各角度实物。软件变换raw逐像素数学测试全部通过且真实LuCI重载预览尺寸正确。
- 所有TZ测试用固定epoch，路由器实时时钟随NTP推进；无法在本轮等待一次真实NTP跳变，但每次都读系统实时钟、没有自己的偏移缓存。
- 完整OpenWrt SDK打包、物理拔插/断电、厂商帧回读仍是历史未测边界。v4保留已验证的USB CDC、procd、热插拔及刷新实现，未做新的协议更改。
- 实际画面为0°横向四核。其它核数/状态卡组合经合成夹具预览，非路由器真机逐一硬件验收。
