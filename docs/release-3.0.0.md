# turing-screen 3.0.0 正式发布说明

日期：2026-12-19。正式版由用户确认采用预览设计后合并、重建、部署。**DeepSeek 完成设计/实现/验证。**

## 1. 交付结果

- H69K 已运行 v3.0.0（PID 7240，`/dev/ttyACM0`，aarch64 静态 musl），实测六温度来源、四核专用模板、单根负载着色占用条、内存/磁盘/网络卡片。
- 用户通过 `v3-preview-r3-confirm` 选择「采用这版，合并并部署到 H69K」；部署后真实 LuCI 取消一个温度至 5 个并保存生效，reload 保持，再恢复第六个保存生效，reload 保持。最后用户答 `h69k-v3-screen-check` observed=`v3-all-ok`：「正常：四核同屏，单条颜色随负载，六温度全部清晰可见」。这是用户目视实物屏的确认。
- 本版是 v2.0.0 的增量替换：保留磁盘替代线程显示、可选网卡、内存、磁盘卡、增量刷新、实测下限、LuCI、按需热插拔和纯 C/OpenWrt 运行方式。

## 2. 正式功能改动

### 2.1 CPU 核数模板，取消分页

| 核数 | 布局 | 核心字号（标签/占用/频率） | 示例 |
|---|---|---|---|
| 2 | 一行两宽格，面板高 70px | 20 / 36 / 20px，完整 GHz | [图](images/template-2-core.png) |
| 4 | 2×2，面板高 90px | 18 / 28 / 18px，完整 GHz | [图](images/template-4-core.png) |
| 6 | 2 行×3 列 | 18 / 30 / 17px，完整 GHz | [图](images/template-6-core.png) |
| 8 | 2 行×4 列（每格 106px） | 17 / 26 / 14px，紧凑 G | [图](images/template-8-core.png) |

`cpu_layout_for()` 按显示的核数选择专用模板，逐核绘制 `C0…C{n-1}` 与占用/频率。删除了旧 v2 的 4 核翻页、`--cpu-first`、`--page_first` JSON 字段、`TS_MAX_CORES_PER_PAGE`、`ts_cpu_metrics.first`。快照仍采全部逻辑核（最多 64）；2–8 核全同屏。3/5/7 核落入相邻模板留空位；>8 核为紧凑矩阵回退（非本轮验收对象，未逐一目测）。

实际最终生产图的 JSON：2核（FIXTURE_USAGE=18,92）约 18.07/92.68%，1800/1500 MHz；4核约 61.43/22.86/85.92/5.71%，1800/1500/2000/1200 MHz；6核约 62.35/22.09/87.21/5.75/45.35/71.26%，再加1600/1400；8核约 61.7/22.58/87.1/5.32/45.74/71.28/100/12.77%，频率到2100/1100。全部 `ncpu==shown==cores.length` 且无 `page_first`。

### 2.2 唯一一根负载着色比例占用条

每核只画一根粗 3–5px 的占用条：暗底轨上按 `round(cell_width * usage / 100)` 从左填充。颜色取未四舍五入的原始 usage：

| 精确占用 x | 颜色 | 示例 RGB565 |
|---|---|---|
| `x < 40` | 绿 `#34d399` | `0x3693` |
| `40 ≤ x < 80` | 黄/琥珀 `#fbbf24` | `0xfde4` |
| `x ≥ 80` | 红 `#f87171` | `0xfb8e` |

显示文本舍入不改变颜色：39.6% 文本「40%」仍绿；79.6% 文本「80%」仍黄。0% 仅暗底轨（长度 0），没有第二条彩色线。原蓝色频率比例条、尝试过的下层通栏压力细条均已删除；频率只保留右侧数字（8核用 `1.80G` 紧凑写法）不参与着色。

边界同模板对照由 `tests/test_thresholds.c` 对生产 `render.c` 的校准/像素测试生成，图 [images/boundary-8-core.png](images/boundary-8-core.png)，输入/实测见 `data/boundary-values.json`。8 核 106px 宽格的 0/39/40/79/80/99/100/50% 填充 0/41/42/84/85/105/106/53 px；绿/绿/黄/黄/红/红/红/黄。42 项断言包括阈值含等号、显示舍入解耦、逐核主条颜色和长度、逐核断言条下方区域没有绿/黄/红像素。**这是合成快照验证，不冒充采集结果。**

### 2.3 1–6 温度来源自动排版

- `TS_MAX_SELECTED_TEMPS=6`。UCI `option temp_source` 逗号序列或 `list temp_source` 保留顺序；JSON `temps[]` 同序，兼容字段 `temp` 为第一项；LuCI 勾选上限由4改6，全部取消等价 auto，>6 不允许提交并提示；后端再多也会只保留前6并日志警告。
- 1 个用 hero（短名左/温度右，48px）；2 个单行两格48px；3 个单行三格40px；4 个单行四格36px；5 个自动两行三列：上排3、下排2居中，30px；6 个两行三列，30px、行间/列间细分隔线，格宽156px、每行35px。5/6 标签取能同时容纳所有短名与读数的最大字号（16 到12px 逐档检查）。温度区仍高76px，不挤压 MEM/DISK/NET。
- 短名：当前各 hwmon/thermal 条目自带 label 生成 ui short_label；thermal zone 加 ` TZ` 区分重复 CPU/GPU。H69K 六真实源：CPU→`CPU`，GPU→`GPU`，WiFi PHY0/1→`WiFi 0`/`WiFi 1`，CPU TZ→`CPU TZ`，GPU TZ→`GPU TZ`。
- 无效项跳过并警告；若全部无效回退 `auto`（本机 hwmon0/temp1_input）并警告；枚举不到任何传感器时显示 `NO TEMP` 和 `--`，其它卡片正常；>6 保留前6并警告。
- 预览/最终测试 `temps-1-row` 到 `temps-6-row` 六档均经真实的夹具采集→JSON→渲染→PNG；5/6 逐张检查和放大真实 H69K 六温区，标签与值无重叠或裁切。2 核+6 温、8 核+6 温组合通过（`docs/images/combo-*.png` 是已采纳预览副本，正式版本相同布局也经 H69K 真机六温验证）。

## 3. H69K 实际部署与验证

设备：192.168.2.1，H69K，ImmortalWrt SNAPSHOT r0-fe797761，RK3568 4 核 ARMv8，Linux 6.18.66 aarch64，4GB RAM；屏 `1a86:5722` 经 `cdc_acm` 为 `/dev/ttyACM0`。

升级过程：备份 v2.0.0（binary/config/ctl/init/两个 hotplug/JS/ACL）到 `/root/ts-v3.0.0-backup`；原子替换 `/usr/bin/turing-screen` 与 LuCI JS；UCI 保留 `br-lan`、`brightness=80`、`interval=0.5`、`delta=1`、`disk=auto`、`show_memory/show_disk=1` 等，把 `temp_source` 设置为真实六源：

```text
hwmon0/temp1_input,hwmon1/temp1_input,hwmon3/temp1_input,hwmon4/temp1_input,thermal_zone0,thermal_zone1
```

六源依次是 CPU(cpu_thermal)、GPU(gpu_thermal)、WiFi PHY0、WiFi PHY1、CPU TZ(cpu-thermal)、GPU TZ(gpu-thermal)，不是猜测或硬编码。`enabled=1 port=auto`。只重启自己的 `turing-screen` 服务，未改其它服务的配置。

最终部署与测试：

- `/etc/init.d/turing-screen` running，PID 7240，`/proc/7240/fd` 有 `/dev/ttyACM0`，`version=turing-screen 3.0.0`，RSS约4716–4720kB，2 线程（显示+采样）。
- 服务日志：loaded config → starting monitor loop (iface=br-lan temp=六个IDs disk=auto interval=0.500s) → panel ready on /dev/ttyACM0 (480x320,invert=0,mirror=0,brightness=80%)。
- 真实统计：frames 431（持续在涨）、steady_samples=32、avg_refresh_ms=122.673、min=63.645、max=155.244、full_frames=1、avg_full_refresh_ms=1779.657、interval_ms=500、offset_ms=250、measured=1。最近成功帧含渲染+发送~0.123s，平均小于0.5s目标周期，无积压。
- Edge 真实登录 LuCI：初始六勾选、v3.0.0、PID 5690；实测下限动态0.123s（最近32稳态均值122.3ms）；预览实际采样4核/br-lan/`/overlay`，六温全部显示，标题可读，无 JS pageerror。
- 真实界面修改 1：取消 `thermal_zone1`→已选5/6→点击「保存并应用」→新进程 PID6726 ready→reload 后仍5个（温度子序列、br-lan、0.5、80、disk auto、mem/disk/delta/enabled保持）。
- 真实界面修改 2：重新勾选→6/6→保存→PID7240→reload仍6个，所有值保持。不是改文件/直接调后端冒充 UI。
- 页面刷新后实测下限0.136s（最近32均值135.1ms），四项 preset 0.5/1/2/5均可用；5温→6温过程中页面预览与真实 JSON/PNG 六源顺序、读数相符。
- 用户目视实物屏最终确认：四核全部同屏、大号占用百分比和频率数字；唯一比例占用条低负载绿、中负载黄、高负载红；CPU/GPU/WiFi0/WiFi1/CPU TZ/GPU TZ 六个都清晰可见无重叠。

产物：`tests/router-v3/final-state-after-visual.txt`、`deploy-output.txt`、`luci-e2e.txt`、`luci-v3-final-fresh.png`（正式最终 PID7240 全页顶部）、`h69k-v3-final.png`（真实六温预览）。`docs/images/h69k-v3-final.png` 与 `docs/images/luci-v3-final.png` 是这两张最终图的文档副本。

## 4. 回归、测试边界与版本哈希

正式源码是 `openwrt/package/turing-screen/`。`analysis/v3-preview/` 是用户批准的冻结原型/预览生成器（其源中 `3.0.0-preview`、只读的 dead `cpu.first`/旧选项解析不进入生产版）。生产版删除了这些旧字段与选项，并且通过原始回归证据复验。

| 测试 | 结果/证据 |
|---|---|
| 最终本地断言 `tests/assert_v3_final.mjs`（Node 重跑可） | **82 PASS / 0 FAIL**，`tests/output-v3-final/assertions.txt`。2/4/6/8 全核计数、顺序、负载/频率、PNG、无分页字段；1–6 温数量/顺序/读数/短名；超限6+警告；UCI六源 list/comma；单项无效跳过；全无效auto回退；2/8核六温组合。 |
| 阈值/着色/唯一色条 | **42 PASS / 0 FAIL**，`tests/output-v3-final/threshold-checks.txt`，含精确 39/40/79/80/99/100、0%、39.6/79.6 文本取整不改变颜色、逐核条长/颜色且下方无色条。 |
| 增量脏矩形 `tests/test_delta.c`（更新为正式v3 4核6温/disk模型） | **DELTA TEST PASSED**，300 轮随机属性、几何边界/容量回退；同帧0矩形；时钟1矩形384px；典型稳态29矩形15360px（6.2%整屏）；负载色阶变化5矩形4608px。见 delta-render-test.txt。 |
| 夹具渲染 | 2/4/6/8模板、1–6温度、>6溢出、UCI list/comma/部分无效/全无效均退出0，PNG为480×320。合成夹具与真实机预览有不同host名（`openwrt-fixture` vs `H69K`），不混淆。 |
| H69K真机 | 最终六温、真实LuCI 5↔6保存持久、Linux aarch64静态程序实际发屏、用户目视确认。 |

**编译产物 SHA-256（最终相同源码、五Linux静态 musl，另Windows主机测试 exe）**：

| 目标 | 大小 (bytes) | SHA-256 |
|---|---:|---|
| x86_64-linux-musl | 2914264 | `f290b83445039b2139012193aadc1838c6caac4974a8ca25b9d75e6eda94c14b` |
| aarch64-linux-musl（H69K 部署） | 3004376 | `c79a0bfa3d613d748a052cc6db209eaf46656535d026e6a300c9492250218309` |
| arm-linux-musleabihf | 2640688 | `60b1718ec79964dcee5837af6006f7db554f4e4a1edd516fce6897b9eabb4a7d` |
| mipsel-linux-musleabi | 2586076 | `481fdcd90bdc0fbf93f290657d2f12da7d30abf03064ed8154338aca9e15e94b` |
| mips-linux-musleabi（大端） | 2593964 | `033f67b577cc117e1d7e5d42b9e42ba7caec5586076b9e2a15743eaee1c50a3a` |
| x86_64-windows-gnu（主机测试） | 1085440 | `90da56738d13eea94beeb166a489de628d7c6fc8d87dcf807d26a580b498c301` |

各 Linux 产物验证为 ET_EXEC、静态、无 PT_INTERP/PT_DYNAMIC；架构/bit/endian 符合（`build/v3-elf-check.txt`）。编译命令来自 `analysis/tools/zig/zig-x86_64-windows-0.17.1/zig.exe`，最终日志 `build/v3-build-summary.txt`，C 编译无警告。LuCI JS `node --check` 通过；真实 Edge 无 pageerror。

正式部署 hash：`/usr/bin/turing-screen`=c79a0bfa…18309；`/www/luci-static/resources/view/turing-screen/control.js`=99350c52…436e0f（42349字节）；`/etc/config/turing-screen`=0875bbe04a999c84de0f500e1a2ae46b78963426edfe0dbfc1a0c95cded451b3；ctl/init/hotplug 等沿用 v2 已实机验证的版本。

### 限制/未宣称

- 2/4/6/8 是本轮指定且逐张验收的 CPU 模板；1/3/5/7 及其他核数不是各自专用验收模板；>8 的紧凑回退未逐一实测。H69K 实际为4核已目视。
- 0.5s 是目标周期；稳态发送约0.12s但波动，页面下限随最近均值更新，不保证每台机器固定毫秒数或硬实时。H69K 用真实回退的 stats 证明 frames 持续增长。
- 屏幕实物观感靠用户目视而非摄像头逐像素采样；PNG是真实读数的离屏输出，和发送到屏的RGB565源帧相同。阈值边界图是合成快照；其它带openwrt-fixture为合成测试数据，只有H69K图是设备真值。
- 未跑完整 OpenWrt SDK 打包；未重新做物理拔插/断电掉线试验（v3 保留 v2 已实测的 cdc_acm unbind/bind 热插拔与无屏门控机制）；未抓取厂商屏固件/回读帧。

## 5. 升级、回退与公开源

- 生产部署脚本 `tools/router-v3-deploy.sh` 记录备份/原子替换/UCI六源/仅重启本服务；凭据只在会话环境，不写仓库。
- 回退到 v2.0.0：把 `/root/ts-v3.0.0-backup/` 中备份的二进制、LuCI JS、config 原子复制回原路径，`/etc/init.d/rpcd reload`，再 `/etc/init.d/turing-screen restart`；这会恢复四温 v2 行为。升级备份仍保留；H69K 临时 `/tmp/ts-v3-prod-stage` 收尾已清理，`/tmp/turing-screen-luci-preview.png` 与 `/tmp/turing-screen-refresh.json` 是 LuCI 实时预览/刷新统计工作文件保留。
- 公开 feed：`https://github.com/zhou1407/turing-screen-feed`，正式版源码、说明、五平台产物与归档同步在 main；发布 receipt 与最终 commit 见 `dist/github-publish-receipt.json`。预览归档 `dist/turing-screen-3.0.0-preview-r3.tar.gz` 只作为历史预览记录。最终正式归档 `dist/turing-screen-3.0.0.tar.gz` 是交付主包。
- 许可 MIT + 第三方 OFL/public-domain（LICENSE、NOTICE、包内许可原文保留）；由 DeepSeek 设计实现和验证。
