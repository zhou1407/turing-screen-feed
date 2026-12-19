# 图灵智显 v3 预览（修订 3）

## 自动核数模板、单根负载着色占用条、1–6 温度自动布局

> **状态：已由用户确认并纳入正式版 v3.0.0。** 本文件保留预览阶段的冻结设计与证据（当时 H69K 仍运行 v2.0.0、只在 `/tmp` 只读预览）。用户随后选择「采用这版，合并并部署到 H69K」；正式源码已合并至 `openwrt/package/turing-screen/`，完成五平台构建并部署 H69K，真实 LuCI 的 5 温取消/保存/重载与恢复 6 温已通过，用户目视确认四核同屏、单条随负载着色、六温度清晰可见。正式版结果见 [release-3.0.0.md](release-3.0.0.md)。下文「未安装/等待确认」等文字描述的是该冻结预览时点。

本修订包含三项待确认改动：

1. **去掉 CPU 自动轮换**：按逻辑核数用 2 / 4 / 6 / 8 核专用排版，每页实际显示全部逻辑核。
2. **每核只保留一根按占用比例绘制的主条，并按负载变色**：`<40%` 绿、`40% ≤ x < 80%` 黄、`≥80%` 红。原来的蓝色频率比例条和后来试过的下层通栏压力细条都已删除；频率只保留数字。
3. **温度可选最多 6 个来源，自动布局**：1 个用整宽大字，2/3/4 个单行递减字号，5/6 个自动切为两行三列。JSON、UCI、预览版 LuCI 和屏幕使用相同顺序，6 个全显示、不分页。

## 1. 核数模板总览（480×320 整屏）

| 核数 | 每核排列 | 字号 | 完整预览 |
|---|---|---|---|
| 2 核 | 1 行 × 2 个宽格 | 占用 36px、完整频率 20px、标签 20px | ![2 核模板](images/template-2-core.png) |
| 4 核 | 2 行 × 2 列 | 占用 28px、完整频率 18px、标签 18px | ![4 核模板](images/template-4-core.png) |
| 6 核 | 2 行 × 3 列（C0–C2 / C3–C5） | 占用 30px、完整频率 17px、标签 18px | ![6 核模板](images/template-6-core.png) |
| 8 核 | 2 行 × 4 列（C0–C3 / C4–C7） | 占用 26px、紧凑频率 14px（`1.80G` = 1.80 GHz）、标签 17px | ![8 核模板](images/template-8-core.png) |

2 核占用 70px 面板高度，其余三档 90px；标题右侧 `LOAD` 图例同时展示三档阈值。温度、内存、磁盘、网络信息保留。2 核夹具用 18% / 92% 展示低 / 高对比；4/6/8 核用夹具原有多核负载。四张图都经过实际采集→渲染→PNG 管线，`shown == ncpu == cores.length`，JSON 已不含 `page_first`。

## 2. 单根比例占用条与颜色阈值

- 每核**唯一一根** 3–5px 高的占用条：先画暗色底轨，再按 `round(格子宽度 × 占用率 / 100)` 的长度画同一根彩色条。0% 时只有暗底轨；没有彩色填充，也没有第二条线。
- 颜色由**未四舍五入的精确占用值**决定：`x < 40` 绿 `#34d399`；`40 ≤ x < 80` 黄 `#fbbf24`；`x ≥ 80` 红 `#f87171`。显示文本仍四舍五入取整：39.6% 显示“40%”但仍为绿色；79.6% 显示“80%”但仍为黄色。
- 彩色主条既表示长度也表示负载等级；频率仅右侧数字，不参与颜色，也没有比例条。下方通栏细条完全移除。

### 同模板边界对照（8 核，合成快照）

![8 核阈值边界](images/boundary-8-core.png)

| 精确负载 | 文本 | 主条宽度（106px 格） | 颜色 |
|---:|---:|---:|---|
| 0% | 0% | 0px，仅暗底轨 | 绿档 |
| 39% | 39% | 41px | 绿 |
| 40% | 40% | 42px | 黄 |
| 50% | 50% | 53px | 黄 |
| 79% | 79% | 84px | 黄 |
| 80% | 80% | 85px | 红 |
| 99% | 99% | 105px | 红 |
| 100% | 100% | 106px | 红 |

图中第一排 C0–C3 = 0/39/40/79%，第二排 C4–C7 = 80/99/100/50%。该图由 `analysis/v3-preview/test_thresholds.c` 直接构造快照并调用预览渲染器生成，与夹具测量图分开。`threshold-checks.txt`：**42 项 PASS，0 FAIL**；包括逐核验证主条长度/颜色、39/40 与 79/80 包含边界，以及主条高度以下区域没有任何绿/黄/红像素（证明没有下层色条）。

## 3. 温度来源 1–6 自动排版

| 数量 | 自动布局 | 温度字号 | 预览 |
|---:|---|---|---|
| 1 | 整宽 hero，左短名、右大数字 | 48px | ![1温度](images/temps-1.png) |
| 2 | 单行 2 等分 | 48px | ![2温度](images/temps-2.png) |
| 3 | 单行 3 等分 | 40px | ![3温度](images/temps-3.png) |
| 4 | 单行 4 等分 | 36px | ![4温度](images/temps-4.png) |
| 5 | 自动两行三列：上排 3 个，下排 2 个居中 | 30px | ![5温度](images/temps-5.png) |
| 6 | 自动两行三列，行间/列间有细分隔线 | 30px | ![6温度](images/temps-6.png) |

5/6 个时每格 156px 宽、两行各 35px 高；标签从 UI 16px 起逐档检查到 12px，取能让所有短名与数值同时容纳的最大字号（不需丢弃任何标签）。温度格含颜色侧标、短名、取整摄氏读数。温度区仍为 76px 高，内存/磁盘/网络卡片不移动。

本地夹具 `root-temp-matrix` 枚举到 6 个原生候选和新增的短名：`CPU PKG`, `CPU Core 0`, `CPU`, `tmp102`, `CPU TZ`, `WiFi TZ`；选择前 N 个时 JSON `temps[]` 的数量/顺序/读数一致，兼容字段 `temp` 镜像第一项。测试值分别约为 45 / 43 / 51.5 / 38.25 / 52 / 41°C（夹具漂移范围内）。六个 PNG 均 480×320，逐张查看无重叠或裁切。

### 真机只读校验（H69K，未安装/未发屏）

把预览版 aarch64 组合程序仅上传到 `/tmp/ts-v3-stage/turing-screen-preview`，`--list-temps` 仍枚举出 6 个真实来源，短名分别为 CPU、GPU、WiFi 0、WiFi 1、CPU TZ、GPU TZ。`--once --json --preview ... --interval 0.5 --iface br-lan --temp-source '前6项'` 退出 0，JSON `temps` 6 项顺序/读数与枚举一致：CPU 43.750°C、GPU 41.875°C、WiFi 0 44.000°C、WiFi 1 44.000°C、CPU TZ 43.750°C、GPU TZ 41.875°C。同期 4 核 CPU 占用 10/8/2/2%（816 MHz）、内存 7.30%、`/overlay` f2fs 13.87%、网口 br-lan 均正常。

![H69K 六温度实机数据预览](images/h69k-six-temps.png)

这是**从真实 H69K 系统读取并渲染的预览 PNG**，不是屏上照片；生产 `/usr/bin/turing-screen` SHA-256 前缀仍 `b64cd7c8…`，后台进程仍为旧 v2.0.0，确认前不会替换。

### 组合与边界行为

- 6 个温度和 2 核大模板 / 8 核模板组合也通过： [2 核+6 温度](images/combo-2-core-six-temp.png)、[8 核+6 温度](images/combo-8-core-six-temp.png)。
- 超过 6 个：只保留前 6 个有效来源，后续忽略；日志 `more than 6 temperature sources; 'hwmon5/temp1_input' ignored`。`temps-overflow` 仍正常渲染并保留前 6 项顺序。
- UCI 的 6 行 `list temp_source` 与逗号连接的单个 `option temp_source` 都得到 6 项；夹入一个无效 ID 会跳过并警告，仍保留其余 6 个有效项；全部无效回退 auto（本夹具为 hwmon0/temp1_input）并告警，不崩溃不退出。
- 预览版 LuCI 副本的最大勾选数/提示/校验改为 6（`analysis/v3-preview/files/luci/turing-screen-control.js`），通过 `node --check`。该文件**尚未安装**，所以真机 LuCI 的 6 项动态交互属于确认后部署验证项，不声称已经实测。
- v2 单条主色条已替代最初两层设计；旧版蓝条和下层细条均不在本修订截图/产物中。

## 4. 自动化核对与产物

- `data/assertions.txt`：**82 项 PASS，0 FAIL**。含四档 CPU 模板全核数/不同频率/占用误差与 PNG，六档温度的数量/顺序/短名/值/兼容字段/PNG，超限保留前 6 并警告，UCI list/comma/单项无效/全无效，2/8 核+6 温度组合。
- `data/temp-assertions.txt`：上述温度与组合部分的明细；`data/threshold-checks.txt`：42 项颜色/条长 PASS。
- 18 张预览 PNG 全部 480×320、461223 字节；`data/manifest.json` 记录每张 SHA-256、真机预览与输入数值。边界图为合成数据，其余带 `openwrt-fixture` 标题的是合成夹具，标题 `H69K` 的图来自真机只读采样。
- 预览 Windows 可执行：`analysis/v3-preview/bin/turing-screen-preview-windows-x86_64.exe`；aarch64 试运行二进制：`analysis/v3-preview/aarch64/turing-screen-preview.aarch64`（SHA-256 `c88f76b501ae3981b92e202c83515012b85518278199c4b814b076ef988bc2fc`）。版本输出 `turing-screen 3.0.0-preview`。
- 源码仍是独立副本 `analysis/v3-preview/src/`，未合并 canonical `openwrt/package/turing-screen/`。交付包 `dist/turing-screen-3.0.0-preview-r3.tar.gz` 含本说明、截图、测量数据与预览源码，供审阅/复现。

## 5. 用户确认与正式发布

用户通过 `v3-preview-r3-confirm` 选择 **采用这版，合并并部署到 H69K**。正式 v3.0.0 已合并、重建、部署，并通过真实 LuCI 和用户实物目视确认；预览源码 `analysis/v3-preview/` 仅作为冻结对照保留，不再是生产来源。详情、最终哈希与测试结果见 [release-3.0.0.md](release-3.0.0.md)。
