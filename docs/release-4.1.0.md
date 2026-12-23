# turing-screen 4.1.0 发布说明 — H69K LAN 成员聚合与独立 WAN 速度卡

日期：2026-12-22（Asia/Shanghai）。版本 `4.1.0`。设计、实现、测试与发布：DeepSeek。

## 1. 问题与结果

H69K（192.168.2.1，ImmortalWrt）的旧网速漏掉 WiFi：只读审计（[tests/h69k-wifi/topology.txt](../tests/h69k-wifi/topology.txt)、[live-counters.txt](../tests/h69k-wifi/live-counters.txt)）确认 `br-lan` 是包含 `WLAN-2.4G,WLAN-5G,eth0,eth1,eth2` 的 Linux bridge，master 自身计数很低，而成员 WLAN-5G 有大量自然流量。旧 v4.0 `sample_net` 只读所选接口自身 rx_bytes/tx_bytes，master 不汇总成员。

按用户确认的方案 1 实现：**汇总全部 br-lan 成员 RX/TX 增量，同时新增独立 WAN 卡**。H69K 已升级 v4.1.0 并保留用户的 90°竖屏、1 s、六温、br-lan、亮度 80、内存/磁盘/delta 设置。LAN 卡青绿色 `LAN br-lan`，标注 `sum of 5 bridge members`；旁边紫色 `WAN eth3` 显示独立 FM350 默认路由口。实际 90°逻辑预览（daemon 同款配置离屏采样）见下图。

![H69K v4.1.0 真实采样](images/h69k-v41-final.png)

## 2. 实现

源码位于 `openwrt/package/turing-screen/src/`；`ts.h`、`src/ts.h` 的 `TS_VERSION` 与包 Makefile 均为 4.1.0。协议、发送、旋转渲染算法没有改变，仍是 v4 的四向原生布局。新增字段 `ts_config.wan_iface[32]`、`show_wan`；`ts_net_metrics.aggregated/member_count/members[192]`；`ts_snapshot.wan`；`TS_MAX_NET_MEMBERS 16`。

- `metrics.c` 的 `net_tracker_t`、`has_bridge_dir`、`scan_bridge_members` 检测 `/sys/class/net/<iface>/brif`，按名称排序缓存成员。`sample_net_tracker` 每采样读每个成员自己的 rx_bytes/tx_bytes，把正增量相加后除以 dt；链路 speed/operstate 仍取 master（unknown 用 carrier）。非 bridge 直接读单接口。**不把 master 计数并入聚合，避免双计。**成员集合变化或计数暂时不可读时清基线、本次报 0，不制造尖峰；计数回退成员本次贡献 0，不产生巨大 wrap；负 dt 不计。
- `default_route_iface` 解析 `/proc/net/route`，只选 IPv4 default（Dest=Mask=0、UP）中 metric 最小者、跳过 lo。H69K 为 eth3。默认 `wan_iface=auto` 先跟随默认路由，无则回退名为 wan 的接口；显式无效名会 stderr 告警并回退。WAN 是单独接口自身的计数，不汇总成员，不并入 LAN。H69K eth3 不在 br-lan 成员中，默认无重复。
- `main.c`：`--wan-iface auto|NAME`、`--show-wan 0|1`；启动日志记录 LAN/ WAN 实际源；JSON `net` 与 `wan` 都有原有字节率字段，另含 `aggregated`, `member_count`, `members`。`show_wan=0` 时 `wan` 为空对象。
- `render.c`：`draw_net_metric_card` / `draw_network_cards`。横屏底部并排 LAN/WAN 两张宽卡；90/270°竖屏底部并排两张窄卡（LAN bridge 数量说明可见）；关闭 WAN 时一张全宽 LAN，其它 CPU、温度、内存、磁盘位置与阈值不变。无线/蜂窝 speed 未报告时显示 UP 而不是虚构 Mbps。
- `config.c` 与 `files/turing-screen.config`：默认 `wan_iface 'auto'`, `show_wan '1'`，旧 v4 配置缺这两项时自动默认。init/hotplug/ctl/ACL/menu 文件未改。
- LuCI `files/luci/turing-screen-control.js`：新增独立 WAN 下拉和显示开关；指标格改为 3 列：CPU AVG、内存、LAN RX、LAN TX、WAN RX、WAN TX；LAN COUNTERS 显示实际成员列表。预览/保存/重载都带 `wan_iface`,`show_wan`。最终修正了 `paintPreview` 的 `wan` 变量声明顺序（先前候选有 TDZ TypeError，最终真实浏览器无错误）。

JSON 真实示例（另见 [router-live.json](../tests/output-v41/router-live.json)）：

```json
"net":{"iface":"br-lan","present":1,"rx_bps":952795.7,"tx_bps":782119,"link_mbps":1000,"up":1,"aggregated":1,"member_count":5,"members":"WLAN-2.4G,WLAN-5G,eth0,eth1,eth2"},
"wan":{"iface":"eth3","present":1,"rx_bps":5737.0,"tx_bps":185990.9,"link_mbps":-1,"up":1,"aggregated":0,"member_count":1,"members":"eth3"}
```

## 3. 验证

### 3.1 H69K 真实成员计数 vs 监控（3 轮）

每轮先读 H69K `/proc/uptime` 和 `/sys/class/net/*/statistics/{rx,tx}_bytes`，再运行生产配置 `turing-screen --once --json --interval 2 --preview ...`（离屏不写串口），再读原始计数。原始窗口约 1.13–1.14 s，而 JSON 内部采样约 1 s；原始计数含进程启动/PNG 落盘边界，因此是独立的交叉验证而非逐字节恒等。速率单位 B/s：

|轮|监控 LAN RX / TX|原始成员合计 RX / TX|WLAN-5G RX / TX|eth0 RX / TX|旧 master RX / TX|WAN eth3 监控 RX / TX|
|---:|---:|---:|---:|---:|---:|---:|
|1|2,154,419.9 / 781,582.7|2,106,041 / 778,991|1,350,035 / 773,326|756,006 / 5,665|1,925 / 1,464|15,005.9 / 1,434,849.1|
|2|2,085,934.2 / 683,757.1|2,022,164 / 680,189|1,381,154 / 673,819|641,010 / 5,966|676 / 1,105|14,692.2 / 1,466,285.1|
|3|2,264,556.4 / 716,980.4|2,163,158 / 714,323|1,451,851 / 708,795|711,270 / 5,491|783 / 1,307|15,288.1 / 1,615,417.6|

WLAN-2.4G 该窗口近似静止（TX 0/404/37 B/s），eth1/eth2 为 0；主导的 WLAN-5G 已进入监控值。LAN 监控/原成员合计 = RX 1.023/1.032/1.047，TX 1.003/1.005/1.004。独立 WAN eth3 的对原始自己计数 = RX 0.939/0.988/1.028，TX 1.006/1.009/1.012。master 才 1–2 KB/s，说明修复真正换了数据源。原始证据 [router-measured-raw.txt](../tests/output-v41/router-measured-raw.txt)、计算 [router-measurements.json](../tests/output-v41/router-measurements.json)。真实自然流量，未人为制造额外负载。

### 3.2 确定性单元与夹具回归

- [tests/test_net_v41.c](../tests/test_net_v41.c) 直接包含真实 `metrics.c`,`util.c`，固定合成 sysfs/proc，[unit-net.txt](../tests/output-v41/unit-net.txt)：**NET_V41_UNIT: 17 PASS, 0 FAIL**。2 s 内成员增量合计 /2 精确等于 RX 6,125,000、TX 2,487,500 B/s，主口巨大诱饵忽略；仅 WiFi 增量 solo 500,000 B/s；新成员/移除重建基线无虚高，后续 400,000 B/s；递减不当 wrap；最低 metric 选 wan；eth0 非桥自身 2,500,000/1,250,000 B/s；负 dt 无害。
- fixture_feed.mjs 的 `FIXTURE_NET_BRIDGE=1` 合成 master 诱饵 + 5 成员，标称聚合 RX12.25MB/s TX4.975MB/s、WAN RX1.25MB/s TX250KB/s、WiFi 占聚合大头。曾见一次夹具重写 brif 临时文件导致基线重置为 0，纯夹具竞态，已改成仅启动时写成员目录。实时 Node 调度有百分比级波动，精确算术以上述 C unit 为准。
- [assert_v41_net.mjs](../tests/assert_v41_net.mjs) → [assertions.txt](../tests/output-v41/assertions.txt)：**89 PASS / 0 FAIL**。四旋转(0/90/180/270)图/ JSON/六温/四核，LAN聚合、独立WAN、eth0非桥、显式WAN、关闭WAN、旧UCI兼容及 help/旧测试。旧阈值/渲染 `RESULT: ALL THRESHOLD AND RENDER CHECKS PASSED (0 failures)`、delta `DELTA TEST PASSED: all checks OK` 已在新源码重编重跑。图： [rot-0.png](../tests/output-v41/rot-0.png)、[rot-90.png](../tests/output-v41/rot-90.png)、[rot-180.png](../tests/output-v41/rot-180.png)、[rot-270.png](../tests/output-v41/rot-270.png)。竖屏两窄卡无重叠/裁切；关闭 WAN 时单宽 LAN 正常。

### 3.3 H69K 真实 LuCI 保存、刷新与恢复

真实 Edge 登录 H69K → 图灵智显屏幕，加载最终 canonical JS `bdc3a383…`，无注入/mock：

|浏览器操作|新 PID|刷新后观察|
|---|---:|---|
|初始 v4.1.0|28438|LAN br-lan，WAN auto→eth3，WAN 开；六温、90° 320×480、1 s、80、内存/磁盘/delta 全保持|
|WAN 下拉选 eth0→保存应用|30665|reload 后仍 eth0；WAN 标题 eth0 独立 RX/TX；LAN 仍 br-lan 五成员汇总；六温/旋转等保持|
|取消显示 WAN→保存应用|31304|reload 后仍关；`WAN —`、占位符，LAN 仍显示；无 JS 错误|
|恢复 auto + WAN 开→保存应用|31905|reload 后 auto/开、实际 eth3；保留全部用户原设置|

最后状态 PID31905 running、4.1.0、fd→/dev/ttyACM0、2 threads、VmRSS 5036 kB，frames31 steady30 avg220.941 ms、full avg1768.865 ms（瞬时值，随后仍变化）。证据 [luci-e2e.txt](../tests/router-v41/luci-e2e.txt)、[luci-probe-final.txt](../tests/router-v41/luci-probe-final.txt)、[router-final-state.txt](../tests/output-v41/router-final-state.txt)、[router-final-hashes.txt](../tests/output-v41/router-final-hashes.txt)。最终实际预览 [h69k-v41-final.png](../tests/router-v41/h69k-v41-final.png) SHA-256 `548121548ffb6bdd310dba503a5cdc6e9b2f8182c31062206747a1ae759e649c`。

![最终真实 LuCI](images/h69k-v41-luci.png)

![WAN 选择与成员说明](images/h69k-v41-wan-controls.png)

## 4. 构建与 H69K 部署/回退

最终源码用 Zig 0.17.1 编译六个目标，全部 exit0 warnings0；[build/v41-build-summary.json](../build/v41-build-summary.json)、[tools/build-v41.ps1](../tools/build-v41.ps1)。

|目标|字节|SHA-256|
|---|---:|---|
|x86_64-linux-musl|2999328|`64015523a939b69e6c2e714f42d22d0f0d1ff6ab76d1000733618b9083e5dd7e`|
|aarch64-linux-musl（已部署）|3076720|`6c5e15c718006b1397b81ad125f96791b3193fec93f5919a73ba5ddcc8637c55`|
|arm-linux-musleabihf|2716056|`5b0c97b1474a2abdba3726b1c27cd6d2c59da52bb5553d5f53f62c44e15e8ec2`|
|mipsel-linux-musleabi|2657576|`54d1b8e4182e971497b68b2e929543e94d9f0eb1261dfbe3bcde281418a434a4`|
|mips-linux-musleabi|2665340|`8d73b8bc1ad1bcf572a4ea36d03c2fb7c47913cbe496142dd5e486ee14599875`|
|x86_64-windows-gnu|1104384|`8420e51cf662f96318fd5522932b1f4af34e7e6facfd154f89c7ba4b318f2f94`|

升级前 H69K `/root/ts-wifi-v4.1-backup/` 保存 v4.0 binary `a6cd9720…`、JS `33173cae…`、config `980864b8…`、ctl `454dc902…` 等，并核对与 live 一致。上传 aarch64 binary 与新 JS 至 `/tmp/ts-v41-stage`，核对 SHA-256 后同目录临时文件 chmod → `mv` 原子安装；UCI 仅新增 `wan_iface='auto'`、`show_wan='1'` commit；reload rpcd、restart turing-screen 自己。未动防火墙、网络接口、时区/NTP或无关服务。首次部署二进制已是最终构建；之后只热更新修正后的 JS 并 rpcd reload。部署回显 [deploy-output.txt](../tests/router-v41/deploy-output.txt)。

当前 H69K `/usr/bin/turing-screen` SHA-256 `6c5e15c7…`，JS `bdc3a383710727d5d99b944c55f7ed4a302cd1e308ae1bc3bcf172bb9de35318`，升级后 config `ea0491c31d681c9d8b87b2629d76d8db71aa3a3d8517c07d747228b21a83ca53`。回退：停止本服务，把备份 binary/JS/config 恢复到原路径，reload rpcd、restart 本服务；或保留新 binary 仅 `uci delete turing-screen.main.wan_iface turing-screen.main.show_wan; uci commit`，旧默认/隐藏 WAN 可用，备份不删除。x86 路由 192.168.1.1 仍是历史 v4.0.0 安装，本轮没有修改。

## 5. 边界与未验证

- 真实 H69K 数据、daemon、真实 LuCI 保存及 ctl 预览已验证；本轮没有获取实物屏幕照片或逐像素比对，也未收到用户对 v4.1 新画面的目视反馈，因此不声称完成了人眼/照片验收。v4.0 历史已有用户目视；v4.1 的浏览器真实 preview 与真实数据一致，daemon ready 且持续发帧。
- 未在 H69K 现场拔插无线客户端/改 bridge 成员；热增删由确定性单元与夹具覆盖。未在其它型号 OpenWrt 真机复测 bridge 逻辑（Linux sysfs 通用）；成员上限16，常规路由足够。
- WAN auto 是 IPv4 `/proc/net/route` 最低 metric 默认路由的启发式，不解析策略路由全表；其它环境可在 LuCI/UCI 明确固定 WAN。若用户手动选 LAN 的成员作为 WAN，两张卡会分别展示聚合和该成员，可能重叠；H69K 默认 eth3 不在成员中，无重叠。
- 指标为 sysfs 接口字节增量的瞬时窗口速率，不包含未出现在接口计数中的硬件加速流量，也不等于运营商签约带宽；无线/蜂窝未知 link speed 显示 UP。显示格式化与原始 JSON bytes/s 浮点略有舍入差异。
- 路由器原本无密码管理界面的安全状态未改；不要暴露到不可信网络。
