# 图灵屏 v4.0.0 预览：四向旋转、竖屏布局与 OpenWrt 本地时间

> **状态：本轮预览已由用户采用，已合并为正式 v4.0.0 并部署到 H69K。** 用户确认“采用这版，部署到 H69K 并发布”；最终已用户目视确认。以下保留候选阶段的冻结预览设计/证据（tests/output-v4-preview、docs/images/v4-preview-*、旧预览归档），正式结论、最终哈希/测试数、真实LuCI四向往返见 [release-4.0.0.md](release-4.0.0.md) 与 [../tests/output-v4-final/](../tests/output-v4-final/)；本文件中“仅预览/尚未部署”等为历史状态。
## 1. 先看哪几张图

| 用途 | 文件（480×320 或 320×480） |
|---|---|
| 0° 横向（合成夹具、六温度） | [rot-0.png](../tests/output-v4-preview/rot-0.png) · [docs 副本](images/v4-preview-rot-0.png) |
| 90° 安装：原生竖屏 320×480 | [rot-90.png](../tests/output-v4-preview/rot-90.png) · [docs 副本](images/v4-preview-rot-90.png) |
| 180° 倒置安装：横向 480×320 | [rot-180.png](../tests/output-v4-preview/rot-180.png) · [docs 副本](images/v4-preview-rot-180.png) |
| 270° 安装：原生竖屏 320×480 | [rot-270.png](../tests/output-v4-preview/rot-270.png) · [docs 副本](images/v4-preview-rot-270.png) |
| H69K 真机数据、只读临时预览：90° 竖屏六温度 | [h69k-rot-90.png](../tests/router-v4/h69k-rot-90.png) · [docs 副本](images/v4-h69k-rot-90.png) |
| 8 核竖屏压力样本（六温度、内存、磁盘、网口全开） | [portrait-core8.png](../tests/output-v4-preview/portrait-core8.png) · [docs 副本](images/v4-preview-portrait-8core.png) |
| 候选 LuCI 的界面预览（仅浏览器注入，未保存） | [luci-v4-ui-preview.png](images/v4-luci-selector.png) |

显示在屏幕上的**逻辑界面都是正向可读的**。`rot-N-raw.png` 是 480×320 面板待发送的原始 RGB565 帧：0°/180° 为横向，180° 原始帧倒置；90°/270° 的原始帧侧转，装到对应转角后从用户方向看是正的。逻辑 PNG 不直接发送，守护先渲染逻辑视图再旋转到 raw 帧，协议、初始化、Δ刷新尺寸都没有改变。

## 2. 旋转实现与用户方向

| LuCI `rotation` / `--rotation` | 逻辑画布与排版 | 480×320 面板 raw 帧 |
|---|---|---|
| `0` | 480×320，保持 v3 横向模板 | 与逻辑图相同 |
| `90` | **320×480 原生竖屏排版** | 逻辑图逆时针 90°（即补偿屏体顺时针安装 90°） |
| `180` | 480×320，横向布局重新绘制 | 逻辑图旋转 180° |
| `270` | **320×480 原生竖屏排版** | 逻辑图顺时针 90°（补偿屏体顺时针安装 270°） |

- `rotation` 表示屏幕的顺时针物理安装转角；0/90/180/270 是 `ts_config.rotation` 字符串整数。非法 UCI 值告警并回退 0，非法 `--rotation` 退出码 2。
- 旋转是纯软件对最终打包帧做像素变换；不修改已经实机验证的控制器 opcode 121/122/110/197 初始化及传输，因此不依赖未验证的硬件方向行为。raw 仍恒为 480×320×2 字节，Δ矩形坐标仍在 raw 面板坐标系。
- Pillow 独立解码检查：raw 逆变换恢复逻辑图，四角度三通道逐像素差异均为 0；180° 是双向倒置，90°/270° 确为相反方向的侧转。记录在 [rotation-pixel-checks.txt](../tests/output-v4-preview/rotation-pixel-checks.txt)。

## 3. 竖屏 320×480 针对尺寸重新排版，不是把横屏压扁

- 顶端两行：第一行主机名与右对齐时钟，第二行 uptime；下面分隔线。无时区后缀。
- CPU 仍**全核同屏**、每核占用百分比、频率与唯一一根比例彩色占用条：1 核单列大行；2 核单列两行；3–4 核两列两行；5–6 核两列三行；7–8 核两列四行。9 核以上沿用旧微型密度回退（本任务未新增验证），2/4/6/8 为主要模板。
- 温度 1–6 自动：1 个 hero；2 个并排两个大瓦片；3–4 个 2 列网格（3 个时最后一项居中）；5 个 2 列×3 行且末项居中；6 个 2×3 完整显示。短名会自动选最大可容纳字号，超长名用省略。
- 内存/磁盘并排，各自保留百分比、容量副标题和比例条；网络是底部高卡，RX/TX 两层大号速率、标题/状态小字。仅内存、仅磁盘、都开、都关四种组合均已渲染；隐藏统计卡时网络占据剩余空间。
- 颜色阈值和 v3 完全一致：`usage < 40` 绿 `#34d399`，`40 ≤ usage < 80` 黄 `#fbbf24`，`usage ≥ 80` 红 `#f87171`；显示文字四舍五入不会改变按未舍入值判断的颜色。仍然每核**只有一根**按比例填充的条，没有下方第二条。
- 预览候选未改变既有配置默认：`rotation '0'`，其它亮度、温度、网卡、磁盘、内存、Δ刷新与实测下限、USB热插拔逻辑保留。

## 4. 本地时间：跟随 OpenWrt `/etc/TZ` 与 NTP 系统时间

审计发现 H69K 用 `/etc/TZ`（`CST-8`，CST +0800）且系统经 NTP (`ntpd`) 维护，但生产守护的环境没有 `TZ`，所以此前 v3 守护帧/预览会按 UTC 显示，Windows 主机预览却碰巧显示本地时间。候选修复：

- 每次画表头前读取 `TS_TZ_FILE`（诊断用）或 `/etc/TZ`，写入 `TZ` 并 `tzset()`；因此运行时修改时区/时令也生效。
- 时钟直接用内核 `time(NULL)`（NTP 校准的是系统实时时钟），`localtime` + `strftime("%H:%M:%S")`；没有手写 +8、没有静态偏移、没有额外时区文字。
- 表头格式固定八字符。NTP 校时改变系统 epoch 后，下一帧就读取新时间；没有单独缓存时钟字符串。
- 固定 UTC epoch `1797659599`（2026-12-19 05:53:19Z）的宿主渲染测试：`CST-8 → 13:53:19`、`UTC0 → 05:53:19`、`EST5EDT` 冬令时 `→ 00:53:19`，同进程切回 `CST-8 → 13:53:19`。四项 PASS。见 [tz-checks.txt](../tests/output-v4-preview/tz-checks.txt)。
- H69K 只读 staged 预览：脚本 `date` 为 `2026-12-19 14:05:00 CST +0800`，同秒生成的 0° PNG 时钟 `14:05:00`；90° 为 `14:05:01`，180° 为 `14:05:02`，270° 为 `14:05:02`。`ubus system info` 的 `localtime - unixtime = 28800 s` 与 +8 一致。四个真实临时预览均直接读取 CPU、温度、内存、磁盘、网卡、时间，没有向实物屏发送。

## 5. LuCI 候选控件

预览 JS 在设置页“显示与刷新”区域加入 `屏幕方向（安装转角）` 下拉（0/90/180/270 中文说明），预览卡显示角度与逻辑分辨率徽章，竖屏图自适应比例（不强制 3:2 裁切）。保存仍走 UCI `rotation`，procd 重启后新进程读配置生成新图和屏显；真实数据预览走现有只读 dry-run，不同时写串口。

候选脚本已 `node --check`；用真实 Edge 对真实 H69K 登录页做了**仅浏览器路由注入**（磁盘上的生产 JS 没有改），成功渲染方向选择器、四个选项和无错预览卡，`PAGE_ERRORS []`。截图见上。该注入页面后端仍是 v3，不应当作“保存后有效”的证据；真实 LuCI 保存持久化、竖屏图在页面自适应以及屏显一致性待用户确认后部署再做端到端验证。

## 6. 验证与覆盖（均为候选）

| 测试 | 结果 | 证据 |
|---|---|---|
| 四角度 JSON/PNG 静态与布局断言 | **72 PASS / 0 FAIL** | [assertions.txt](../tests/output-v4-preview/assertions.txt)，[manifest.json](../tests/output-v4-preview/manifest.json) |
| 阈值 + 单条填充像素（候选渲染器） | **42 PASS / 0 FAIL** | [threshold-checks.txt](../tests/output-v4-preview/threshold-checks.txt)，[boundary-8-core.png](../tests/output-v4-preview/boundary-8-core.png) |
| raw ↔ view 像素可逆 | 四角度 mismatch 0 | [rotation-pixel-checks.txt](../tests/output-v4-preview/rotation-pixel-checks.txt) |
| TZ 宿主渲染 | 4/4 PASS | [tz-checks.txt](../tests/output-v4-preview/tz-checks.txt) |
| Δ矩形/渲染回归 | DELTA TEST PASSED；随机 300 轮，稳态像素约全屏 6.2% | [delta-render-test.txt](../tests/output-v4-preview/delta-render-test.txt) |
| 竖屏 1/2/4/6/8 核 × 六温度全开 | 全部 PNG 320×480，渲染正常，逐图目视无重叠裁切 | `portrait-core{1,2,4,6,8}.png/.json` |
| 竖屏温度 1–5 ×自动排版 | 全部 PNG 320×480、JSON 源数/顺序正确，逐图目视无溢出 | `portrait-temp{1..5}.png/.json` |
| 竖屏内存/磁盘开关组合 | 都开/仅内存/仅磁盘/都关四图正常 | `portrait-four-{nostats,memonly,diskonly}.png` |
| UCI rotation 270 / 缺失 / 非法45 / CLI非法45 / CLI180 | 270→320×480；缺失→0；非法UCI警告回退0；CLI45→exit2；CLI180覆盖有效 | `cfg-rotation*.json/.err.txt`、`cli-rotation*.json/.err.txt` |
| H69K 真机数据只读预览 | 四角度均 exit0，JSON 六温、四核、真实磁盘和网络；raw 全为 480×320 | [tests/router-v4-dryrun-detail.txt](../tests/router-v4-dryrun-detail.txt)，`tests/router-v4/h69k-rot-*.png` |

注意：`rot-*` 与 `portrait-core*` 的数值来自合成 `/proc`/`/sys` 夹具，用来检查布局/字段，不是 H69K 的测量值。真机图在 `tests/router-v4/`，它们的 CPU 使用率低是设备当时空闲；数字与 JSON 来自真实路由器。渲染 PNG 是设备端 dry-run 产物回传，不是实物屏幕照片。

## 7. 尚未验证 / 需要确认

1. 候选没有部署到 H69K；H69K 仍运行正式 v3.0.0，备份与配置未动。staged `/tmp` 验证结束会清理。
2. LuCI 真实保存/重新载入持久化、重启服务后屏显方向、浏览器垂直预览比例，以及真屏在 90/180/270 安装方向下的观感均待确认后实机 E2E 和用户目视。
3. 当前只对 2/4/6/8 主流模板和竖屏 1–8 核做视觉检查；>8 核竖屏沿用微格回退，不宣称完整优化。
4. 宿主 180° 逻辑预览是正向的 480×320 图，raw 是倒置帧；不能直接把逻辑 PNG 当作已倒置的 raw。

## 8. 产物与复现

- 候选源码/包：`turing-screen/analysis/v4-preview/package/turing-screen/`；生产 `turing-screen/openwrt/package/turing-screen/` 没改。
- 候选 Windows：`turing-screen/build/v4-preview/turing-screen-preview.exe`（1,097,728 B，SHA-256 `6de8fa26cb6bddae4ea292b05d521d713bc825c81f126c592de8286df7099320`），`--version` 为 `turing-screen 4.0.0-preview`。
- 候选 aarch64 staged：`turing-screen/build/v4-preview/turing-screen-preview.aarch64`（3,055,120 B，SHA-256 `39e6852054d4521bfe25d5c0f2b42984de94dfad7c799f993e63e7b0082fce7b`）。
- 输出：`turing-screen/tests/output-v4-preview/`（93 个文件，完整哈希见 `manifest.json`）；真实路由器证据：`turing-screen/tests/router-v4/`。
- 归档：`turing-screen/dist/turing-screen-4.0.0-preview.tar.gz`（仅候选预览，不是正式发布）。
- 重跑：`tests/assert_v4_preview.mjs`；`analysis/v4-preview/tests/test_rotation_pixels.py`；`analysis/v4-preview/package/turing-screen/tests/test_tz.c`；`tests/test_thresholds.c`、`tests/test_delta.c` 分别用 v4 源 include/链接。
