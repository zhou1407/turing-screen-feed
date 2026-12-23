// Generates and continuously updates a fake /proc + /sys tree used to test
// turing-screen's Linux metric collection without a router.
// Usage: node fixture_feed.mjs ROOT [durationMs=15000] [tickMs=100]
import fs from 'node:fs';
import path from 'node:path';
const root = process.argv[2];
const durationMs = Number(process.argv[3] || '15000');
const tickMs = Number(process.argv[4] || '100');
if (!root) { console.error('usage: fixture_feed.mjs ROOT [durationMs] [tickMs]'); process.exit(2); }
if (process.env.FIXTURE_DEBUG) console.error('argv=' + JSON.stringify(process.argv) + ' duration=' + durationMs + ' tick=' + tickMs);
const put = (rel, data) => {
  const p = path.join(root, rel);
  fs.mkdirSync(path.dirname(p), { recursive: true });
  // Preview copy writes atomically so a reader never observes a half-written proc file.
  const tmp = p + '.tmp-' + process.pid;
  fs.writeFileSync(tmp, data);
  fs.renameSync(tmp, p);
};
const baseCores = [
  { u: 62, f: 1800000 },
  { u: 23, f: 1500000 },
  { u: 87, f: 2000000 },
  { u: 5, f: 1200000 },
];
// Default is the 4-core fixture above. FIXTURE_CORES=1..64 selects the core count.
const coreCount = Math.max(1, Math.min(64, Number(process.env.FIXTURE_CORES || '4') || 4));
const extraUsage = [45, 71, 100, 12, 56, 0, 33, 94, 8, 67, 40, 80, 20, 50, 75, 99];
const extraFreq = [1600, 1400, 2100, 1100, 1750, 1300, 1900, 1000, 1500, 950, 1650, 1250, 1850, 1200, 1550, 1000];
const cores = [];
for (let i = 0; i < coreCount; i++) {
  if (i < baseCores.length) cores.push(baseCores[i]);
  else cores.push({ u: extraUsage[(i - 4) % extraUsage.length], f: extraFreq[(i - 4) % extraFreq.length] * 1000 });
}
// Preview-only workload override: FIXTURE_USAGE="18,92" (one value per core).
const previewUsage = (process.env.FIXTURE_USAGE || '').split(',').filter(s => s.trim() !== '').map(Number).filter(Number.isFinite);
for (let i = 0; i < previewUsage.length && i < cores.length; i++) cores[i].u = Math.max(0, Math.min(100, previewUsage[i]));

// Jiffy accumulators are floating point; only the printed values are floored.
// One wall second adds HZ=100 jiffies, independent of the fixture tick length.
const accum = cores.map((c, i) => ({
  user: 5000 + i * 1000, nice: 0, system: 2000 + i * 300,
  idle: 50000 + i * 7000, iowait: 0, irq: 0, softirq: 0, steal: 0,
}));
const nets = {
  lo: { rx: 1000, tx: 1000, speed: null, oper: 'unknown' },
  eth0: { rx: 900000000, tx: 10000000, speed: 1000, oper: 'up', rxInc: 625000, txInc: 312500 },
  'br-lan': { rx: 300000000, tx: 80000000, speed: 1000, oper: 'up', rxInc: 500000, txInc: 50000 },
  wan: { rx: 50000000, tx: 5000000, speed: 100, oper: 'up', rxInc: 125000, txInc: 25000 },
  wlan0: { rx: 100, tx: 200, speed: null, oper: 'down', rxInc: 0, txInc: 0 },
};
// Opt-in synthetic Linux bridge and IPv4 route table. The bridge master's own
// counters remain intentionally tiny: accelerated WiFi/member traffic only
// appears in the member counters. Expected totals per 100 ms while stable:
// br-lan members: eth0 (625000,312500) + eth1 (80000,40000) + eth2 (10000,5000)
//   + wlan0 (120000,45000) + wlan1 (390000,95000) => rx 1225000, tx 497500.
// Separately, wan is 125000/25000 and is the lowest-metric default route.
// Therefore expected aggregated rates are rx 12.25 MB/s, tx 4.975 MB/s;
// WiFi members alone contribute 5.1 MB/s rx and 1.4 MB/s tx (41.63% / 28.14%).
// br-lan master alone would falsely report only 10 kB/s rx and 5 kB/s tx.
if (process.env.FIXTURE_NET_BRIDGE === '1') {
  nets.eth0 = { rx: 100000000, tx: 30000000, speed: 1000, oper: 'up', rxInc: 625000, txInc: 312500 };
  nets['br-lan'] = { rx: 300000, tx: 80000, speed: 1000, oper: 'up', rxInc: 1000, txInc: 500 };
  nets.eth1 = { rx: 50000000, tx: 10000000, speed: 1000, oper: 'up', rxInc: 80000, txInc: 40000 };
  nets.eth2 = { rx: 20000000, tx: 5000000, speed: 1000, oper: 'up', rxInc: 10000, txInc: 5000 };
  nets.wlan0 = { rx: 1100000, tx: 600000, speed: null, oper: 'up', rxInc: 120000, txInc: 45000 };
  nets.wlan1 = { rx: 9000000, tx: 2000000, speed: null, oper: 'up', rxInc: 390000, txInc: 95000 };
  nets.wan = { rx: 12000000, tx: 2400000, speed: 1000, oper: 'up', rxInc: 125000, txInc: 25000 };
}
const threads = [
  { pid: 100, tid: 101, comm: 'netifd', per: 0.6 },
  { pid: 100, tid: 102, comm: 'kworker/u8:2', per: 0.1 },
  { pid: 200, tid: 201, comm: 'nginx', per: 0.85 },
  { pid: 200, tid: 202, comm: 'ksoftirqd/2', per: 0.2 },
  { pid: 300, tid: 301, comm: 'dropbear', per: 0.03 },
  { pid: 400, tid: 401, comm: 'irq/45-eth0', per: 0.4 },
].map(t => ({ ...t, acc: 0, shown: 0 }));
const tempBase = { coretemp: 45000, cpu_thermal: 51500, tmp102: 38250, 'cpu-thermal': 52000, 'wifi-thermal': 41000 };
let ticks = 0;
let simMs = 0; // simulated wall time, advanced from the real monotonic clock each tick
function writeAll() {
  // ---- CPU ----
  const total = { user: 0, nice: 0, system: 0, idle: 0, iowait: 0, irq: 0, softirq: 0, steal: 0 };
  for (const a of accum) for (const k of Object.keys(total)) total[k] += a[k];
  const line = (label, a) => `${label} ${Math.floor(a.user)} ${a.nice} ${Math.floor(a.system)} ${Math.floor(a.idle)} ${a.iowait} ${a.irq} ${a.softirq} ${a.steal}\n`;
  let stat = line('cpu ', total);
  accum.forEach((a, i) => { stat += line('cpu' + i, a); });
  put('proc/stat', stat);
  let cinfo = '';
  cores.forEach((c, i) => {
    put(`sys/devices/system/cpu/cpu${i}/cpufreq/scaling_cur_freq`, String(c.f) + '\n');
    cinfo += `processor\t: ${i}\nmodel name\t: Fixture RV/ARM CPU\ncpu MHz\t\t: ${(c.f / 1000).toFixed(3)}\n\n`;
  });
  put('proc/cpuinfo', cinfo);
  // ---- network ----
  for (const [name, n] of Object.entries(nets)) {
    put(`sys/class/net/${name}/statistics/rx_bytes`, String(n.rx) + '\n');
    put(`sys/class/net/${name}/statistics/tx_bytes`, String(n.tx) + '\n');
    put(`sys/class/net/${name}/operstate`, n.oper + '\n');
    if (n.speed !== null) put(`sys/class/net/${name}/speed`, String(n.speed) + '\n');
  }
  if (process.env.FIXTURE_NET_BRIDGE === '1') {
    put('proc/net/route', 'Iface\tDestination\tGateway\tFlags\tRefCnt\tUse\tMetric\tMask\tMTU\tWindow\tIRTT\n' +
      'eth0\t00000000\t0101A8CD\t0003\t0\t0\t20\t00000000\t0\t0\t0\n' +
      'wan\t00000000\t0101A8CD\t0003\t0\t0\t10\t00000000\t0\t0\t0\n' +
      'wan\t0001A8CD\t00000000\t0001\t0\t0\t0\t00FFFFFF\t0\t0\t0\n');
  }
  // ---- temperatures (slow sine drift around a fixed base) ----
  const drift = Math.round(250 * Math.sin(simMs / 2000));
  put('sys/class/hwmon/hwmon0/name', 'coretemp\n');
  put('sys/class/hwmon/hwmon0/temp1_input', String(tempBase.coretemp + drift) + '\n');
  put('sys/class/hwmon/hwmon0/temp1_label', 'Package id 0\n');
  put('sys/class/hwmon/hwmon0/temp2_input', String(tempBase.coretemp - 2000 + drift) + '\n');
  put('sys/class/hwmon/hwmon0/temp2_label', 'Core 0\n');
  put('sys/class/hwmon/hwmon1/name', 'cpu_thermal\n');
  put('sys/class/hwmon/hwmon1/temp1_input', String(tempBase.cpu_thermal + drift) + '\n');
  put('sys/class/hwmon/hwmon2/name', 'tmp102\n');
  put('sys/class/hwmon/hwmon2/temp1_input', String(tempBase.tmp102 + drift) + '\n');
  put('sys/class/hwmon/hwmon2/temp1_label', 'board\n');
  put('sys/class/thermal/thermal_zone0/type', 'cpu-thermal\n');
  put('sys/class/thermal/thermal_zone0/temp', String(tempBase['cpu-thermal'] + drift) + '\n');
  put('sys/class/thermal/thermal_zone1/type', 'wifi-thermal\n');
  put('sys/class/thermal/thermal_zone1/temp', String(tempBase['wifi-thermal'] + drift) + '\n');
  // ---- memory / misc ----
  put('proc/meminfo', `MemTotal:         251936 kB\nMemFree:          100000 kB\nMemAvailable:     180000 kB\nBuffers:           10000 kB\nCached:            70000 kB\nSwapCached:            0 kB\n`);
  put('proc/uptime', (3 * 86400 + 1234 + simMs / 1000).toFixed(2) + ' 100.00\n');
  put('proc/sys/kernel/hostname', 'openwrt-fixture\n');
  // ---- storage usage (synthetic /proc/ts_mock_disks; read-only/pseudo skipped) ----
  const diskDrift = Math.round(5000 * Math.sin(simMs / 1500));
  put('proc/ts_mock_disks', [
    '/rom /dev/root squashfs 83200 83200 0 ro',
    `/overlay /dev/loop0 f2fs 734016 ${101632 + diskDrift} 632384 rw`,
    '/ /dev/root overlayfs 734016 101632 632384 ro',
    `/data /dev/sda1 ext4 2097152 ${524288 + diskDrift} 1572864 rw`,
    '/mnt/usb /dev/sdb1 vfat 786432 622592 163840 rw',
    '/tmp tmpfs tmpfs 204800 2000 202800 rw',
  ].join('\n') + '\n');
  // ---- legacy thread files remain in this synthetic root (v2 ignores them) ----
  const shownNow = new Map();
  for (const t of threads) {
    const cur = Math.floor(t.acc);
    let toks = ['S', String(t.pid), '1', '1', '0', '-1', '4194560', '0', '0', '0', '0', String(cur), '0'];
    while (toks.length < 50) toks.push('0');
    while (shownNow.get(t.pid) === undefined) shownNow.set(t.pid, []);
    shownNow.get(t.pid).push(t.tid);
    put(`proc/${t.pid}/task/${t.tid}/stat`, `${t.tid} (${t.comm}) ${toks.join(' ')}\n`);
  }
}
// Membership is written once, never atomically rewritten inside brif/: a live
// reader scans that directory and must not see temporary member files.
if (process.env.FIXTURE_NET_BRIDGE === '1') {
  for (const member of ['eth0', 'eth1', 'eth2', 'wlan0', 'wlan1'])
    put('sys/class/net/br-lan/brif/' + member, '1\n');
}
writeAll();
// Fixed-rate synchronous stepping. This avoids setInterval coalescing / timer
// throttling differences between Node builds, which would distort rate checks.
const sleeper = new Int32Array(new SharedArrayBuffer(4));
const start = performance.now();
let last = start;
while (performance.now() - start <= durationMs) {
  Atomics.wait(sleeper, 0, 0, tickMs);
  const now = performance.now();
  const dtMs = now - last;
  last = now;
  simMs += dtMs;
  ticks++;
  // HZ=100: account counters by the real elapsed time, so a late timer wakeup
  // does not change the represented CPU %, byte rates or thread percentages.
  const jiffies = dtMs / 10;
  accum.forEach((a, i) => {
    const busy = jiffies * cores[i].u / 100;
    a.user += busy * 0.75;
    a.system += busy * 0.25;
    a.idle += jiffies - busy;
  });
  // rxInc/txInc are bytes per 100 ms; t.per is a fraction of one CPU core.
  for (const n of Object.values(nets)) { n.rx += n.rxInc * dtMs / 100; n.tx += n.txInc * dtMs / 100; }
  for (const t of threads) t.acc += t.per * jiffies;
  writeAll();
}
process.exit(0);
