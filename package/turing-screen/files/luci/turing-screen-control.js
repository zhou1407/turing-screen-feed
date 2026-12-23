'use strict';
'require view';
'require fs';
'require uci';
'require ui';
'require poll';

/* LuCI control deck for the Turing 3.5-inch USB status display.
 * The browser never chooses a command or arbitrary path: the root helper
 * exposes only fixed verbs (status / temps / ifaces / disks / preview / apply). */

var CTL = '/usr/libexec/turing-screen-ctl';
var PREVIEW_PATH = '/tmp/turing-screen-luci-preview.png';

function safeExec(params) {
	return fs.exec(CTL, params).catch(function(err) {
		return { code: -1, stdout: '', stderr: (err && err.message) || String(err) };
	});
}

function parseStatus(raw) {
	try {
		var lines = String(raw || '').trim().split(/\r?\n/);
		return JSON.parse(lines[lines.length - 1] || '{}');
	} catch (e) { return null; }
}

function parseTemps(raw) {
	var out = [], auto = '';
	String(raw || '').split(/\r?\n/).forEach(function(line) {
		var t = line.trim(), m;
		if ((m = t.match(/^auto\s*->\s*(\S+)/))) { auto = m[1]; return; }
		if (t.charAt(0) == '*') t = t.slice(1).trim();
		m = t.match(/^(\S+)\s+(-?[0-9.]+)\s*C\s+(.+)$/);
		if (m) out.push({ id: m[1], c: parseFloat(m[2]), label: m[3], auto: line.trim().charAt(0) == '*' });
	});
	return { list: out, auto: auto };
}

function parseIfaces(raw) {
	var out = [], auto = '';
	String(raw || '').split(/\r?\n/).forEach(function(line) {
		var t = line.trim(), m;
		if ((m = t.match(/^auto\s*->\s*(\S+)/))) { auto = m[1]; return; }
		if (t.charAt(0) == '*') t = t.slice(1).trim();
		m = t.match(/^(\S+)\s+(up|down|unknown)\s+(.+)$/);
		if (m) out.push({ name: m[1], state: m[2], link: m[3].trim(), auto: line.trim().charAt(0) == '*' });
	});
	return { list: out, auto: auto };
}

function parseDisks(raw) {
	var out = [], auto = '';
	String(raw || '').split(/\r?\n/).forEach(function(line) {
		var t = line.trim(), m;
		if ((m = t.match(/^auto\s*->\s*(\S+)/))) { auto = m[1]; return; }
		var starred = line.trim().charAt(0) == '*';
		if (starred) t = t.slice(1).trim();
		m = t.match(/^(\S+)\s+(\S+)\s+([0-9.]+)\s+([0-9.]+)\s+([0-9.]+)\s+([0-9.]+)%\s+(\S+)/);
		if (m) out.push({ mount: m[1], fstype: m[2], totalMiB: parseFloat(m[3]), usedMiB: parseFloat(m[4]), availMiB: parseFloat(m[5]), pct: parseFloat(m[6]), source: m[7], auto: starred });
	});
	return { list: out, auto: auto };
}

function fmtMiB(mib) {
	var n = Number(mib); if (!isFinite(n)) return '—';
	return n >= 1024 ? (n / 1024).toFixed(2) + ' GiB' : (n >= 100 ? n.toFixed(0) : n.toFixed(1)) + ' MiB';
}

function fmtRate(v) {
	if (v == null || !isFinite(v)) return '—';
	var n = Math.max(0, Number(v)), i = 0, units = ['B/s', 'KB/s', 'MB/s', 'GB/s'];
	while (n >= 1024 && i < units.length - 1) { n /= 1024; i++; }
	return (i == 0 ? Math.round(n).toString() : n >= 100 ? n.toFixed(0) : n >= 10 ? n.toFixed(1) : n.toFixed(2)) + ' ' + units[i];
}

function shortTempName(t) {
	var s = (t.short_label || '').trim();
	if (s) return s;
	var label = String(t.label || t.id || '温度');
	return label.split(':')[0].replace(/_/g, ' ');
}

var CSS = [
'.ts-luci{--ts-ink:#10262e;--ts-ink2:#48636b;--ts-muted:#6e858c;--ts-line:#d8e5e8;--ts-surface:#fff;--ts-soft:#eef5f6;--ts-accent:#087f8c;--ts-accent2:#6d43d8;--ts-good:#0b8a62;--ts-bad:#bf3c45;--ts-warn:#a86200;--ts-shadow:0 12px 32px rgba(16,43,51,.08);max-width:1120px;margin:0 auto;padding:0 2px 36px;color:var(--ts-ink);font-family:"PingFang SC","Microsoft YaHei","Noto Sans SC",system-ui,-apple-system,sans-serif;box-sizing:border-box}',
'.ts-luci *{box-sizing:border-box}',
'.ts-hero{position:relative;overflow:hidden;display:grid;grid-template-columns:minmax(0,1fr) auto;gap:20px 28px;padding:28px 32px 24px;border-radius:24px;color:#e7f7ff;background:radial-gradient(circle at 84% 0%,rgba(51,214,229,.26),transparent 36%),radial-gradient(circle at 12% 120%,rgba(139,99,255,.24),transparent 42%),linear-gradient(130deg,#0a1926,#102a3a);border:1px solid rgba(105,223,237,.22);box-shadow:0 18px 42px rgba(7,24,38,.2)}',
'.ts-kicker{font:600 12px/1.4 "JetBrains Mono","SFMono-Regular",Consolas,monospace;letter-spacing:.16em;color:#6ce4ee;margin-bottom:10px}',
'.ts-luci .ts-hero h2{font-size:32px!important;line-height:1.25;letter-spacing:-.02em;margin:0 0 10px!important;color:#f2fbff!important;font-weight:700;border:0!important;padding:0!important;background:none!important;box-shadow:none!important;text-shadow:none!important}',
'.ts-luci .ts-hero h2 span{font-weight:400;color:#8fdce6!important;margin-left:4px}',
'.ts-hero p{margin:0;color:#a9c8d4;font-size:14px;line-height:1.7;max-width:62ch}',
'.ts-state{align-self:start;display:flex;align-items:center;gap:10px;padding:9px 15px;border-radius:999px;border:1px solid rgba(159,225,237,.26);background:rgba(8,22,34,.42);min-height:40px}',
'.ts-dot{width:9px;height:9px;border-radius:50%;background:#91a5b2;flex:0 0 auto}',
'.ts-state strong{display:block;font-size:14px;line-height:1.25;color:#f2fbff;font-weight:650}',
'.ts-state small{display:block;font-size:12px;color:#a9c8d4;line-height:1.35;margin-top:1px;font-variant-numeric:tabular-nums}',
'.ts-state.is-running .ts-dot{background:#42e1aa;box-shadow:0 0 0 4px rgba(66,225,170,.14)}',
'.ts-state.is-stopped .ts-dot{background:#ff9b69}',
'.ts-state.is-running small{color:#9fe5ce}',
'.ts-facts{grid-column:1/-1;display:grid;grid-template-columns:1.2fr 1fr .6fr;gap:0;border-top:1px solid rgba(147,216,231,.16);padding-top:18px}',
'.ts-fact{padding:0 22px;border-left:1px solid rgba(147,216,231,.16);min-width:0}',
'.ts-fact:first-child{padding-left:0;border-left:0}',
'.ts-fact span{display:block;font:600 11px/1.4 "JetBrains Mono",Consolas,monospace;letter-spacing:.1em;color:#6fb8c7;margin-bottom:4px}',
'.ts-fact strong{display:block;font-size:14px;font-weight:550;color:#e4f5fb;overflow-wrap:anywhere}',
'.ts-grid{display:grid;grid-template-columns:minmax(0,480px) minmax(0,1fr);gap:24px;align-items:start;margin-top:22px}',
'.ts-preview-card{border-radius:22px;padding:18px 18px 16px;background:radial-gradient(circle at 90% 0%,rgba(131,93,240,.16),transparent 42%),#0a1724;color:#dff5fb;border:1px solid rgba(88,173,193,.25);box-shadow:0 16px 36px rgba(8,25,37,.16)}',
'.ts-eyebrow{display:flex;align-items:center;justify-content:space-between;gap:10px;margin-bottom:12px;min-height:32px}',
'.ts-eyebrow strong{font-size:14px;font-weight:600;letter-spacing:.03em;color:#e2f6fc}',
'.ts-live{display:inline-flex;align-items:center;gap:6px;font:500 11px/1.4 "JetBrains Mono",Consolas,monospace;letter-spacing:.06em;color:#7bd6e3}',
'.ts-live:before{content:"";width:6px;height:6px;border-radius:50%;background:#45d5e4}',
'.ts-shot{border-radius:12px;overflow:hidden;background:#08131f;border:1px solid rgba(146,216,231,.2);line-height:0}',
'.ts-shot img{display:block;width:100%;height:auto;object-fit:contain}',
		'.ts-shot.is-portrait{background:linear-gradient(135deg,#08131f,#0d1d2a)}',
		'.ts-shot.is-portrait img{width:auto;max-width:100%;max-height:520px;margin:0 auto}',
'.ts-preview-meta{display:flex;align-items:center;justify-content:space-between;gap:10px;margin-top:12px;min-height:34px;flex-wrap:wrap}',
'.ts-preview-meta small{font-size:12px;color:#82a9b8;font-variant-numeric:tabular-nums}',
'.ts-btn-refresh{border:1px solid rgba(106,220,233,.35);background:rgba(36,157,175,.14);color:#a8edf4;border-radius:8px;padding:6px 13px;font-size:13px;line-height:1.5;cursor:pointer;min-height:32px}',
'.ts-btn-refresh:hover{border-color:#63d7e4;background:rgba(41,167,185,.24);color:#e9fcff}',
'.ts-btn-refresh:disabled{opacity:.55;cursor:wait}',
'.ts-btn-refresh:focus-visible,.ts-apply:focus-visible,.ts-reset:focus-visible,.ts-quick button:focus-visible,.ts-luci input:focus-visible,.ts-luci select:focus-visible,.ts-luci summary:focus-visible{outline:2px solid #22b8cb;outline-offset:2px}',
'.ts-metrics{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:8px;margin-top:12px}',
'.ts-metric{padding:9px 10px;border-radius:10px;background:rgba(115,195,214,.075);border:1px solid rgba(143,215,227,.11);min-width:0}',
'.ts-metric span{display:block;font:500 10px/1.4 "JetBrains Mono",Consolas,monospace;letter-spacing:.09em;text-transform:uppercase;color:#78b4c2;margin-bottom:4px}',
'.ts-metric strong{display:block;font-size:14px;line-height:1.45;color:#e8f8fc;font-variant-numeric:tabular-nums;font-weight:550;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;min-height:20px}',
'.ts-metric.wide{grid-column:span 3}',
'.ts-sensor-line{grid-column:1/-1;display:flex;gap:8px 14px;align-items:baseline;flex-wrap:wrap}',
'.ts-sensor-line span{font:500 10px/1.4 "JetBrains Mono",Consolas,monospace;letter-spacing:.09em;color:#78b4c2}',
'.ts-sensor-line strong{font-size:14px;font-weight:550;color:#e8f8fc;font-variant-numeric:tabular-nums}',
'.ts-form{background:var(--ts-surface);border:1px solid var(--ts-line);border-radius:22px;padding:22px 24px 20px;box-shadow:var(--ts-shadow)}',
'.ts-form-title{font-size:18px;line-height:1.4;margin:0 0 4px;font-weight:650;color:var(--ts-ink)}',
'.ts-form-lead{font-size:13px;line-height:1.65;color:var(--ts-ink2);margin:0 0 16px}',
'.ts-group{border:0;padding:16px 0 0;margin:0 0 16px;border-top:1px solid var(--ts-line)}',
'.ts-group:first-of-type{border-top:0;padding-top:0}',
'.ts-legend{font:600 12px/1.4 "JetBrains Mono",Consolas,monospace;letter-spacing:.06em;color:var(--ts-accent);padding:0;margin-bottom:11px;display:flex;align-items:center;gap:8px}',
'.ts-legend:before{content:"";width:4px;height:13px;border-radius:2px;background:var(--ts-accent)}',
'.ts-field{display:block;min-width:0;margin-bottom:12px}',
'.ts-label{font-size:13px;line-height:1.5;font-weight:650;color:var(--ts-ink);display:block;margin-bottom:5px}',
'.ts-label output{float:right;font:600 13px/1.5 "JetBrains Mono",Consolas,monospace;color:var(--ts-accent);font-variant-numeric:tabular-nums}',
'.ts-hint{display:block;font-size:12px;line-height:1.6;color:var(--ts-muted);margin-top:4px}',
'.ts-two{display:grid;grid-template-columns:1fr 1fr;gap:4px 16px}',
'.ts-luci input[type=range]{width:100%;height:24px;margin:0;accent-color:var(--ts-accent);cursor:pointer}',
'.ts-luci input[type=number],.ts-luci input[type=text],.ts-luci select{width:100%;max-width:none;height:36px;border:1px solid var(--ts-line);border-radius:8px;background:var(--ts-soft);color:var(--ts-ink);padding:5px 10px;font-size:14px;box-shadow:none;min-height:36px}',
'.ts-luci select{padding-right:28px}',
'.ts-luci input[type=checkbox]{accent-color:var(--ts-accent);width:16px;height:16px;min-height:16px;margin:0;flex:0 0 auto;cursor:pointer}',
'.ts-luci input:disabled,.ts-luci select:disabled{opacity:.48;cursor:not-allowed}',
'.ts-presets{display:flex;gap:4px;margin-top:5px;flex-wrap:wrap}',
'.ts-quick button{border:1px solid var(--ts-line);border-radius:6px;background:transparent;color:var(--ts-ink2);padding:2px 8px;font:500 12px/1.5 "JetBrains Mono",Consolas,monospace;cursor:pointer;min-height:24px}',
'.ts-quick button:hover{border-color:var(--ts-accent);color:var(--ts-accent)}',
'.ts-quick button:disabled{opacity:.38;cursor:not-allowed;text-decoration:line-through}',
'.ts-quick button:disabled:hover{border-color:var(--ts-line);color:var(--ts-ink2)}',
'.ts-switches{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-bottom:12px}',
'.ts-switch{display:flex;align-items:center;gap:9px;border:1px solid var(--ts-line);background:var(--ts-soft);border-radius:10px;padding:9px 11px;min-height:42px;font-size:13px;font-weight:550;color:var(--ts-ink);cursor:pointer}',
'.ts-switch span{display:block}',
'.ts-sensor-box{border:1px solid var(--ts-line);border-radius:10px;overflow:hidden;background:var(--ts-soft);margin-bottom:8px}',
'.ts-auto{display:flex;align-items:center;gap:9px;padding:10px 12px;font-size:13px;line-height:1.5;font-weight:550;cursor:pointer;color:var(--ts-ink)}',
'.ts-auto small{font-weight:400;color:var(--ts-muted);font-size:12px}',
'.ts-sensors{display:grid;grid-template-columns:1fr 1fr;gap:6px;padding:0 8px 8px}',
'.ts-sensor{display:flex;align-items:center;gap:8px;min-width:0;padding:8px 9px;border:1px solid var(--ts-line);border-radius:8px;background:var(--ts-surface);cursor:pointer}',
'.ts-sensor:hover{border-color:var(--ts-accent)}',
'.ts-sensor.is-selected{border-color:var(--ts-accent);box-shadow:inset 3px 0 0 var(--ts-accent)}',
'.ts-sensor-copy{min-width:0;flex:1}',
'.ts-sensor-copy strong{display:block;font:550 11px/1.45 "JetBrains Mono",Consolas,monospace;color:var(--ts-ink);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}',
'.ts-sensor-copy small{display:block;font-size:11px;line-height:1.4;color:var(--ts-muted);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}',
'.ts-sensor-value{font:600 13px/1.4 "JetBrains Mono",Consolas,monospace;color:var(--ts-accent);white-space:nowrap;font-variant-numeric:tabular-nums}',
'.ts-empty{padding:12px;margin:0;color:var(--ts-muted);font-size:13px}',
'.ts-temp-note{font-size:12px;line-height:1.6;color:var(--ts-muted);margin:5px 0 0}',
'.ts-advanced{border-top:1px solid var(--ts-line);margin-top:4px;padding-top:12px}',
'.ts-advanced summary{cursor:pointer;font-size:13px;font-weight:600;color:var(--ts-ink2);line-height:1.5;list-style:none;display:flex;align-items:center;gap:6px;min-height:30px}',
'.ts-advanced summary:before{content:"+";font:500 16px/1 "JetBrains Mono",Consolas,monospace;color:var(--ts-accent);display:inline-block;width:14px}',
'.ts-advanced[open] summary:before{content:"−"}',
'.ts-advanced-body{padding-top:12px}',
'.ts-advanced .ts-switches{margin-bottom:0}',
'.ts-actions{display:flex;align-items:center;gap:10px;flex-wrap:wrap;margin-top:18px;padding-top:16px;border-top:1px solid var(--ts-line)}',
'.ts-apply{appearance:none;border:1px solid #087783;border-radius:10px;background:linear-gradient(180deg,#0e96a5,#087f8c);color:#fff;font-size:14px;font-weight:650;line-height:1.4;padding:9px 20px;min-height:40px;cursor:pointer;box-shadow:0 6px 14px rgba(8,127,140,.2)}',
'.ts-apply:hover{filter:brightness(1.07)}',
'.ts-apply:disabled{opacity:.6;cursor:wait;filter:none}',
'.ts-reset{appearance:none;border:1px solid var(--ts-line);border-radius:10px;background:transparent;color:var(--ts-ink2);font-size:13px;font-weight:550;padding:8px 13px;min-height:38px;cursor:pointer}',
'.ts-reset:hover{border-color:var(--ts-accent);color:var(--ts-accent)}',
'.ts-msg{flex-basis:100%;min-height:20px;font-size:12px;line-height:1.6;color:var(--ts-ink2);margin:0;padding:0 0 0 2px}',
'.ts-msg[data-tone=ok]{color:var(--ts-good)}',
'.ts-msg[data-tone=err]{color:var(--ts-bad)}',
'.ts-msg[data-tone=warn]{color:var(--ts-warn)}',
'.ts-foot{font-size:12px;line-height:1.65;color:var(--ts-muted);margin:12px 0 0}',
'.ts-foot code{font:11px/1.5 "JetBrains Mono",Consolas,monospace;color:var(--ts-ink2);background:var(--ts-soft);border-radius:4px;padding:1px 4px}',
'@media (prefers-color-scheme:dark){.ts-luci{--ts-ink:#e5f3f7;--ts-ink2:#a9c0c8;--ts-muted:#86a0a9;--ts-line:#294251;--ts-surface:#101d28;--ts-soft:#152632;--ts-accent:#52d6e6;--ts-accent2:#b59bff;--ts-good:#6ee7b7;--ts-bad:#ff9ca3;--ts-shadow:0 16px 36px rgba(0,0,0,.22)}.ts-sensor.is-selected{box-shadow:inset 3px 0 0 #52d6e6}.ts-apply{border-color:#45bfce;background:linear-gradient(180deg,#1aa8b8,#0b8594)}.ts-btn-refresh{color:#a8edf4}}',
'@media (max-width:940px){.ts-grid{grid-template-columns:minmax(0,1fr)}.ts-preview-card{max-width:540px;margin:0 auto;width:100%}.ts-form{padding:20px}}',
'@media (max-width:600px){.ts-hero{grid-template-columns:1fr;padding:22px 20px 20px;border-radius:18px}.ts-hero h2{font-size:26px}.ts-state{justify-self:start}.ts-facts{grid-template-columns:1fr;gap:12px}.ts-fact{padding:0;border-left:0}.ts-form{padding:18px 16px}.ts-two,.ts-switches,.ts-sensors{grid-template-columns:1fr}.ts-metrics{grid-template-columns:repeat(2,minmax(0,1fr))}.ts-metric.wide{grid-column:auto}.ts-sensor-line{grid-column:auto}.ts-preview-card{padding:12px 12px 14px;border-radius:18px}}',
'@media (prefers-reduced-motion:reduce){.ts-luci *{scroll-behavior:auto!important;transition:none!important;animation:none!important}}',
'.ts-loading{padding:36px;text-align:center;color:#6e858c;font-size:14px}'
].join('\n');

return view.extend({
	load: function() {
		return Promise.all([
			uci.load('turing-screen'),
			safeExec(['status']),
			safeExec(['temps']),
			safeExec(['ifaces']),
			safeExec(['disks'])
		]);
	},

	render: function(data) {
		var sec = uci.get('turing-screen', 'main') || {};
		var statusRes = data[1], tempInfo = parseTemps(data[2].stdout), ifaceInfo = parseIfaces(data[3].stdout);
		var diskInfo = parseDisks(data[4] && data[4].stdout);
		var initialStatus = parseStatus(statusRes.stdout) || {};
		var latestStatus = initialStatus;
		function val(k, d) { var v = sec[k]; return (v == null || v === '') ? d : v; }
		function bool(v, d) { return v == null || v === '' ? d : !(v === '0' || v === 0 || v === false || v === 'false' || v === 'off' || v === 'no'); }

		var rawTemp = sec.temp_source == null ? 'auto' : Array.isArray(sec.temp_source) ? sec.temp_source.join(',') : String(sec.temp_source);
		var selectedTemps = rawTemp == 'auto' || !rawTemp ? [] : rawTemp.split(',').map(function(s) { return s.trim(); }).filter(function(s) { return s && s != 'auto'; });
		var selectedIface = String(val('iface', 'auto'));
		var selectedWanIface = String(val('wan_iface', 'auto'));
		var selectedShowWan = bool(val('show_wan', '1'), true);
		var selectedPort = String(val('port', 'auto'));
		var selectedDisk = String(val('disk', 'auto'));
		var selectedRotation = String(parseInt(val('rotation', '0'), 10) || 0);
		if (['0', '90', '180', '270'].indexOf(selectedRotation) < 0) selectedRotation = '0';

		function field(label, control, hint) {
			return E('label', { 'class': 'ts-field' }, [E('span', { 'class': 'ts-label' }, label), control, hint ? E('small', { 'class': 'ts-hint' }, hint) : '']);
		}
		function sensorNode(t) {
			var checked = selectedTemps.indexOf(t.id) >= 0;
			return E('label', { 'class': 'ts-sensor' + (checked ? ' is-selected' : ''), title: t.label }, [
				E('input', { type: 'checkbox', 'data-temp-id': t.id }),
				E('span', { 'class': 'ts-sensor-copy' }, [E('strong', {}, t.id), E('small', {}, t.label)]),
				E('span', { 'class': 'ts-sensor-value' }, isFinite(t.c) ? t.c.toFixed(1) + '°C' : '—')
			]);
		}

		var autoTempText = tempInfo.auto ? ('自动选择 · 当前 → ' + tempInfo.auto) : '自动选择最优来源';
		var sensors = tempInfo.list.length ? tempInfo.list.map(sensorNode) : [E('p', { 'class': 'ts-empty' }, '未发现可用的温度来源。请检查 hwmon / thermal_zone 驱动。')];

		var ifaceOpts = [E('option', { value: 'auto' }, '自动选择（当前 → ' + (ifaceInfo.auto || '未知') + '）')];
		ifaceInfo.list.forEach(function(n) {
			ifaceOpts.push(E('option', { value: n.name }, n.name + '  ·  ' + n.state + '  ·  ' + n.link));
		});
		if (selectedIface != 'auto' && !ifaceInfo.list.some(function(n) { return n.name == selectedIface; }))
			ifaceOpts.push(E('option', { value: selectedIface }, selectedIface + '  ·  当前已配置（本次未枚举到）'));

		var wanOpts = [E('option', { value: 'auto' }, '自动选择（最低跃点 IPv4 默认路由）')];
		ifaceInfo.list.forEach(function(n) {
			wanOpts.push(E('option', { value: n.name }, n.name + '  ·  ' + n.state + '  ·  ' + n.link));
		});
		if (selectedWanIface != 'auto' && !ifaceInfo.list.some(function(n) { return n.name == selectedWanIface; }))
			wanOpts.push(E('option', { value: selectedWanIface }, selectedWanIface + '  ·  当前已配置（本次未枚举到）'));

		var portOpts = [E('option', { value: 'auto' }, '自动识别 Turing 屏（1a86:5722）')];
		if (selectedPort != 'auto' && !(initialStatus.usb || []).some(function(u) { return '/dev/' + u == selectedPort; }))
			portOpts.push(E('option', { value: selectedPort }, selectedPort + '  ·  当前已配置'));
		(initialStatus.usb || []).forEach(function(u) { portOpts.push(E('option', { value: '/dev/' + u }, '/dev/' + u + '  ·  USB 已识别')); });

		var diskOpts = [E('option', { value: 'auto' }, '自动选择（当前 → ' + (diskInfo.auto || '暂无可用读写文件系统') + '）')];
		diskInfo.list.forEach(function(d) { diskOpts.push(E('option', { value: d.mount }, d.mount + '  ·  ' + d.fstype + '  ·  ' + d.pct.toFixed(1) + '% 已用  ·  ' + fmtMiB(d.usedMiB) + ' / ' + fmtMiB(d.totalMiB))); });
		if (selectedDisk != 'auto' && !diskInfo.list.some(function(d) { return d.mount == selectedDisk; }))
			diskOpts.push(E('option', { value: selectedDisk }, selectedDisk + '  ·  当前已配置（本次未枚举到）'));
		var presetBtns = [0.5, 1, 2, 5].map(function(v) { return E('button', { type: 'button', 'class': 'ts-quick-btn', 'data-interval': String(v) }, v + ' s'); });

		var groups = [
			E('fieldset', { 'class': 'ts-group' }, [
				E('legend', { 'class': 'ts-legend' }, '显示与刷新'),
				E('div', { 'class': 'ts-switches' }, [
					E('label', { 'class': 'ts-switch' }, [E('input', { id: 'ts-enabled', type: 'checkbox' }), E('span', {}, '启用屏幕服务（关闭后释放 USB 串口）')])
				]),
				field('屏幕方向（安装转角）', E('select', { id: 'ts-rotation' }, [
					E('option', { value: '0' }, '0° · 横向仪表盘（480×320）'),
					E('option', { value: '90' }, '90° · 顺时针安装，竖屏布局（320×480）'),
					E('option', { value: '180' }, '180° · 倒置安装，横向倒转显示（480×320）'),
					E('option', { value: '270' }, '270° · 逆时针安装，竖屏布局（320×480）')
				]), '按屏幕实际安装方向选择。90°/270° 使用单独设计的竖屏排版，并自动把原始 480×320 面板帧软件旋转；180° 保持横向内容布局，只把整帧倒转。下方预览为装好后正看的逻辑界面。'),
				E('div', { 'class': 'ts-two' }, [
					field(['屏幕亮度（0% 最暗 → 100% 最亮）', E('output', { 'id': 'ts-brightness-out', for: 'ts-brightness' }, '')], E('input', { id: 'ts-brightness', type: 'range', min: '0', max: '100', step: '1' }), '数值越高屏幕越亮：0% 为最低亮度，100% 为最高亮度。驱动会按面板的亮度极性换算原始寄存器值；保存应用后立即按设置值重新初始化亮度。'),
					field('刷新间隔（秒）', E('input', { id: 'ts-interval', type: 'number', min: '0.001', step: '0.001', inputmode: 'decimal' }), E('span', {}, [E('span', { 'class': 'ts-presets' }, presetBtns), E('span', { id: 'ts-refresh-note', style: 'display:block;margin-top:4px' }, '正在读取实测刷新耗时…')]))
				]),
				E('p', { 'class': 'ts-hint', style: 'margin-top:-4px' }, '下限会按本机最近实测的稳态平均帧耗时（渲染 + 发送）自动更新，不再是固定最小间隔。采样在周期半程、送屏在整周期，互不占用同一时段；来不及的周期会跳过而不积压。整屏模式下按整屏平均耗时限制，关闭增量刷新前请留意。')
			]),
			E('fieldset', { 'class': 'ts-group' }, [
				E('legend', { 'class': 'ts-legend' }, '信息卡片与磁盘'),
				E('div', { 'class': 'ts-switches' }, [
					E('label', { 'class': 'ts-switch' }, [E('input', { id: 'ts-show-memory', type: 'checkbox' }), E('span', {}, '显示内存信息')]),
					E('label', { 'class': 'ts-switch' }, [E('input', { id: 'ts-show-disk', type: 'checkbox' }), E('span', {}, '显示磁盘空间卡片与使用率柱条')]),
					E('label', { 'class': 'ts-switch' }, [E('input', { id: 'ts-show-wan', type: 'checkbox' }), E('span', {}, '显示独立的 WAN 速度卡')])
				]),
				field('磁盘 / 文件系统', E('select', { id: 'ts-disk' }, diskOpts), '仅枚举可写文件系统并跳过只读、tmpfs 等伪文件系统；默认优先 /overlay，再按类型与挂载点评分。可显示挂载点、容量、已用/总量与 25/50/75% 刻度的柱条。')
			]),
			E('fieldset', { 'class': 'ts-group' }, [
				E('legend', { 'class': 'ts-legend' }, '网口与温度来源'),
				field('监控网口（LAN / 主汇总）', E('select', { id: 'ts-iface' }, ifaceOpts), '若所选是 Linux bridge（如 br-lan），会把 /sys/class/net/<接口>/brif 下当前全部成员端口的收发字节增量相加，WiFi 与以太网成员都计入；非桥接口（如 eth0）只用自己的计数，不会重复累加。链路速率来自所选主接口，无线可能为 unknown。'),
				field('独立 WAN 网口（第二张速度卡）', E('select', { id: 'ts-wan-iface' }, wanOpts), 'auto 跟随最低跃点的 IPv4 默认路由（H69K 为承载 FM350 的 eth3），也可以在枚举结果中固定某一个口。WAN 使用该接口自己的计数，不包含 LAN 桥成员，也不受上面 LAN 网口选择影响；两块速率卡并排显示，可关闭 WAN 卡。'),
				E('div', { 'class': 'ts-field' }, [
					E('span', { 'class': 'ts-label' }, '温度来源（可同时显示多个）'),
					E('div', { 'class': 'ts-sensor-box' }, [
						E('label', { 'class': 'ts-auto' }, [E('input', { id: 'ts-temp-auto', type: 'checkbox' }), E('span', {}, ['自动选择最优来源', E('br'), E('small', {}, autoTempText)])]),
						E('div', { 'class': 'ts-sensors' }, sensors)
					]),
					E('p', { 'class': 'ts-temp-note' }, '可勾选 1–6 个来源；所选数量自动决定单行大字或两行紧凑排版，全部同时显示。全部取消勾选则保存为 auto。屏幕按来源短名与实时温度展示。'),
					E('p', { 'class': 'ts-temp-note', id: 'ts-temp-warn', role: 'status' }, '')
				])
			]),
			E('details', { 'class': 'ts-advanced' }, [
				E('summary', {}, '高级：朝向、串口与传输方式'),
				E('div', { 'class': 'ts-advanced-body' }, [
					field('串口设备', E('select', { id: 'ts-port' }, portOpts), '一般保持自动，只匹配 USB ID 1a86:5722 的 Turing 屏，不会占用 4G 模块的 ttyUSB。'),
					E('div', { 'class': 'ts-switches' }, [
						E('label', { 'class': 'ts-switch' }, [E('input', { id: 'ts-invert', type: 'checkbox' }), E('span', {}, '上下翻转（invert）')]),
						E('label', { 'class': 'ts-switch' }, [E('input', { id: 'ts-mirror', type: 'checkbox' }), E('span', {}, '左右镜像（mirror）')]),
						E('label', { 'class': 'ts-switch' }, [E('input', { id: 'ts-delta', type: 'checkbox' }), E('span', {}, '增量刷新（delta）')])
					]),
					E('p', { 'class': 'ts-hint' }, 'delta 开启时首帧仍为整屏，之后只发送变化的矩形；关闭则每帧发送完整 480×320 图画。修改方向、invert/mirror 或亮度后应用会重新初始化屏幕；方向由软件旋转，invert/mirror 是面板控制器的附加扫描选项。')
				])
			])
		];
		groups.push(E('div', { 'class': 'ts-actions' }, [
			E('button', { id: 'ts-apply', type: 'button', 'class': 'ts-apply' }, '保存并应用'),
			E('button', { id: 'ts-reset', type: 'button', 'class': 'ts-reset' }, '重新载入已保存配置'),
			E('p', { id: 'ts-msg', 'class': 'ts-msg', role: 'status', 'aria-live': 'polite' }, ''),
			E('p', { 'class': 'ts-foot' }, ['配置写入 ', E('code', {}, '/etc/config/turing-screen'), ' 并由 procd 重新加载监控进程。服务禁用时仅保存设置，不占用屏幕。'])
		]));

		var statusBox = E('div', { id: 'ts-state', 'class': 'ts-state' }, [
			E('span', { 'class': 'ts-dot', 'aria-hidden': 'true' }), E('div', {}, [E('strong', { id: 'ts-state-title' }, '读取状态…'), E('small', { id: 'ts-state-sub' }, '正在连接服务')])
		]);
		var hero = E('section', { 'class': 'ts-hero' }, [
			E('div', {}, [
				E('div', { 'class': 'ts-kicker' }, 'TURING DISPLAY / LOCAL CONSOLE'),
				E('h2', {}, ['图灵智显', E('span', {}, '3.5″')]),
				E('p', {}, '把 USB 小屏调成清晰、顺手的系统仪表盘。左边预览按当前配置离屏渲染，右边选择网口、温度、磁盘与要展示的信息，保存后由路由器上的 procd 服务立即应用。')
			]),
			statusBox,
			E('div', { 'class': 'ts-facts' }, [
				E('div', { 'class': 'ts-fact' }, [E('span', {}, 'USB · 1A86:5722'), E('strong', { id: 'ts-usb' }, '检测中…')]),
				E('div', { 'class': 'ts-fact' }, [E('span', {}, 'OUTPUT'), E('strong', { id: 'ts-port-state' }, '—')]),
				E('div', { 'class': 'ts-fact' }, [E('span', {}, 'DAEMON'), E('strong', { id: 'ts-version' }, '—')])
			])
		]);

		var previewMeta = E('small', { id: 'ts-preview-meta' }, '点击刷新，读取路由器实时样本');
		var previewImg = E('img', { id: 'ts-preview-img', alt: '图灵屏实时画面预览（480×320）' });
		var previewCard = E('section', { 'class': 'ts-preview-card', 'aria-label': '屏幕预览' }, [
			E('div', { 'class': 'ts-eyebrow' }, [E('strong', {}, '屏幕预览'), E('span', { 'id': 'ts-rotation-badge', 'class': 'ts-live' }, '0° · 480×320')]),
			E('div', { 'class': 'ts-shot', id: 'ts-shot' }, previewImg),
			E('div', { 'class': 'ts-preview-meta' }, [previewMeta, E('button', { id: 'ts-refresh', type: 'button', 'class': 'ts-btn-refresh' }, '刷新预览')]),
			E('div', { 'class': 'ts-metrics' }, [
				E('div', { 'class': 'ts-metric' }, [E('span', {}, 'CPU AVG'), E('strong', { id: 'ts-m-cpu' }, '—')]),
				E('div', { 'class': 'ts-metric' }, [E('span', {}, 'MEMORY'), E('strong', { id: 'ts-m-mem' }, '—')]),
				E('div', { 'class': 'ts-metric' }, [E('span', {}, 'LAN RX'), E('strong', { id: 'ts-m-rx' }, '—')]),
				E('div', { 'class': 'ts-metric' }, [E('span', {}, 'LAN TX'), E('strong', { id: 'ts-m-tx' }, '—')]),
				E('div', { 'class': 'ts-metric' }, [E('span', {}, 'WAN RX'), E('strong', { id: 'ts-m-wanrx' }, '—')]),
				E('div', { 'class': 'ts-metric' }, [E('span', {}, 'WAN TX'), E('strong', { id: 'ts-m-wantx' }, '—')]),
				E('div', { 'class': 'ts-sensor-line' }, [E('span', {}, 'LAN COUNTERS'), E('strong', { id: 'ts-m-lan' }, '—')]),
				E('div', { 'class': 'ts-sensor-line' }, [E('span', {}, 'TEMPERATURES'), E('strong', { id: 'ts-m-temps' }, '—')]),
				E('div', { 'class': 'ts-sensor-line' }, [E('span', {}, 'STORAGE'), E('strong', { id: 'ts-m-disk' }, '—')])
			])
		]);

		var form = E('section', { 'class': 'ts-form', 'aria-label': '屏幕设置' }, [
			E('h3', { 'class': 'ts-form-title' }, '屏幕设置'),
			E('p', { 'class': 'ts-form-lead' }, '修改后点“保存并应用”才会写入配置并重启监控进程。预览只读取主机数据，不会向屏幕发送任何内容。'),
			E('div', {}, groups)
		]);

		var root = E('div', { 'class': 'ts-luci' }, [E('style', { type: 'text/css' }, CSS), E('style', { type: 'text/css' }, '/* Argon appends generic form buttons to custom views; our own apply flow is authoritative. */ #view .cbi-page-actions{display:none!important}'), hero, E('div', { 'class': 'ts-grid' }, [previewCard, form])]);

		function q(id) { return root.querySelector('#' + id); }
		function setChecked(id, value) { q(id).checked = !!value; }
		function msg(text, tone) { var el = q('ts-msg'); el.textContent = text || ''; if (tone) el.setAttribute('data-tone', tone); else el.removeAttribute('data-tone'); }

		/* Fill form controls from UCI. */
		setChecked('ts-enabled', bool(val('enabled', '1'), true));
		q('ts-brightness').value = String(Math.max(0, Math.min(100, parseInt(val('brightness', '80'), 10) || 0)));
		q('ts-brightness-out').textContent = q('ts-brightness').value + '%';
		q('ts-interval').value = String(val('interval', '2'));
		setChecked('ts-show-memory', bool(val('show_memory', '1'), true));
		setChecked('ts-show-disk', bool(val('show_disk', '1'), true));
		setChecked('ts-show-wan', selectedShowWan);
		setChecked('ts-invert', bool(val('invert', '0'), false));
		setChecked('ts-mirror', bool(val('mirror', '0'), false));
		q('ts-rotation').value = selectedRotation;
		setChecked('ts-delta', bool(val('delta', '1'), true));
		q('ts-disk').value = selectedDisk;
		q('ts-iface').value = selectedIface;
		q('ts-wan-iface').value = selectedWanIface;
		q('ts-port').value = selectedPort;
		q('ts-temp-auto').checked = selectedTemps.length === 0;
		var boxes = Array.prototype.slice.call(root.querySelectorAll('input[data-temp-id]'));
		boxes.forEach(function(b) { b.checked = selectedTemps.indexOf(b.getAttribute('data-temp-id')) >= 0; });

		function syncTemps(changed) {
			var chosen = boxes.filter(function(b) { return b.checked; });
			boxes.forEach(function(b) { b.parentNode.classList.toggle('is-selected', b.checked); });
			if (chosen.length > 6) { changed.checked = false; q('ts-temp-warn').textContent = '最多同时选择 6 个温度来源。'; return; }
			if (chosen.length === 0) q('ts-temp-auto').checked = true;
			else q('ts-temp-auto').checked = false;
			q('ts-temp-warn').textContent = chosen.length ? ('已选 ' + chosen.length + ' / 6 个来源，将按数量自动排版并同时显示在屏幕上。') : '未单独勾选，按自动评分选择一个最优来源。'
		}
		q('ts-temp-auto').addEventListener('change', function() {
			if (this.checked) boxes.forEach(function(b) { b.checked = false; });
			syncTemps(null);
		});
		boxes.forEach(function(b) { b.addEventListener('change', function() { syncTemps(b); }); });
		q('ts-brightness').addEventListener('input', function() { q('ts-brightness-out').textContent = this.value + '%'; });
		root.querySelectorAll('[data-interval]').forEach(function(btn) {
			btn.addEventListener('click', function() { q('ts-interval').value = btn.getAttribute('data-interval'); });
		});
		q('ts-delta').addEventListener('change', function() { updateRefreshLimit(); });

		function paintStatus(st) {
			var box = q('ts-state'), title = q('ts-state-title'), sub = q('ts-state-sub');
			var enabledOff = st.enabled === 0 || st.enabled === '0';
			var hasUsb = !!(st.usb && st.usb.length);
			box.className = 'ts-state ' + (st.running ? 'is-running' : 'is-stopped');
			title.textContent = st.running ? '屏幕服务运行中' : (enabledOff ? '服务已禁用' : (hasUsb ? '屏幕服务未运行' : '等待 USB 屏幕'));
			sub.textContent = st.running ? ('PID ' + (st.pid == null ? '—' : st.pid) + (st.device ? ' · /dev/' + st.device : ' · 等待 USB 设备'))
				: (enabledOff ? '在下方启用后保存并应用' : (hasUsb ? '可点击“保存并应用”启动监控进程' : '插入图灵 3.5″ 后由 USB hotplug 自动启动'));
			q('ts-usb').textContent = hasUsb ? ('已识别 · ' + st.usb.join(', ')) : '未检测到设备';
			q('ts-port-state').textContent = st.device ? '/dev/' + st.device : '—';
			q('ts-version').textContent = st.version ? st.version.replace(/^turing-screen\s+/, 'v') : '—';
			latestStatus = st;
			updateRefreshLimit();
		}

		/* The minimum interval is measured, not a constant: steady delta frames use
		 * avg_refresh_ms (render + send, rounded up to the next millisecond). With
		 * delta unchecked the full-frame average applies, so switching modes cannot
		 * silently set an interval shorter than a whole-screen transfer. */
		function updateRefreshLimit() {
			var rf = (latestStatus && latestStatus.refresh) || {};
			var deltaOn = q('ts-delta').checked, input = q('ts-interval'), note = q('ts-refresh-note');
			var fullMs = Number(rf.avg_full_refresh_ms) || 0;
			var lim = 0, timingNote = '';
			if (deltaOn) {
				if (Number(rf.measured) && Number(rf.avg_refresh_ms) > 0) {
					lim = Math.ceil(Number(rf.avg_refresh_ms));
					timingNote = '最近 ' + (Number(rf.steady_samples) || 0) + ' 个稳态样本，平均渲染+发送 ' + Number(rf.avg_refresh_ms).toFixed(1) + ' ms';
				}
			} else if (fullMs > 0) {
				lim = Math.ceil(fullMs);
				timingNote = '整屏平均 ' + fullMs.toFixed(1) + ' ms（' + (Number(rf.full_frames) || 0) + ' 个整屏样本）';
			}
			input.min = lim > 0 ? String(lim / 1000) : '0.001';
			if (lim > 0) note.textContent = '当前实测下限 ' + (lim / 1000).toFixed(3) + ' s · ' + timingNote + '，向上取整到毫秒。低于它的间隔会被拒绝。';
			else if (deltaOn) note.textContent = (Number(rf.full_frames) > 0 ? '首帧整屏已测，正在等待第一个稳态增量帧；测量完成前不强制下限，可填写任意正数。' : '正在等待第一个稳态增量帧并测量耗时；完成前不强制下限，可填写任意正数。');
			else note.textContent = '尚无整屏耗时样本；首帧完成后会自动更新整屏下限。';
			root.querySelectorAll('[data-interval]').forEach(function(btn) {
				var v = Number(btn.getAttribute('data-interval'));
				btn.disabled = lim > 0 && v * 1000 < lim;
				btn.title = btn.disabled ? ('低于当前实测下限 ' + (lim / 1000).toFixed(3) + ' s') : '';
			});
		}

		var statusBusy = false;
		function refreshStatus() {
			if (statusBusy) return Promise.resolve();
			statusBusy = true;
			return safeExec(['status']).then(function(res) {
				var st = parseStatus(res.stdout);
				if (st) paintStatus(st); else q('ts-state-sub').textContent = (res.stderr || '状态读取失败').trim();
			}).finally(function() { statusBusy = false; });
		}

		var previewUrl = null, previewBusy = false;
		function paintPreview(j) {
			var wan = j.wan || {};
			var temperature = (j.temps || []).length ? j.temps.map(function(t) { return shortTempName(t) + ' ' + Number(t.temp_c).toFixed(1) + '°C'; }).join('  /  ') : ((j.temp && j.temp.valid) ? j.temp.temp_c.toFixed(1) + '°C' : '—');
			q('ts-m-cpu').textContent = Number(j.cpu.avg_usage).toFixed(1) + '%';
			q('ts-m-mem').textContent = Number(j.mem.used_pct).toFixed(1) + '%';
			q('ts-m-rx').textContent = fmtRate(j.net.rx_bps);
			q('ts-m-tx').textContent = fmtRate(j.net.tx_bps);
			q('ts-m-temps').textContent = temperature;
			var dk = j.disk || {};
			q('ts-m-disk').textContent = dk.valid ? (dk.mount + ' · ' + Number(dk.used_pct).toFixed(1) + '% · ' + fmtMiB(dk.used_kb / 1024) + ' / ' + fmtMiB(dk.total_kb / 1024)) : '—';
			q('ts-m-disk').title = dk.valid ? (dk.source + ' · ' + dk.fstype + ' · 可用 ' + fmtMiB(dk.available_kb / 1024)) : '未选择或未发现可写的存储文件系统';
			var rot = Number(j.rotation) || 0, vw = Number(j.view_width) || 480, vh = Number(j.view_height) || 320;
			q('ts-shot').classList.toggle('is-portrait', vh > vw);
			q('ts-rotation-badge').textContent = String(rot).padStart(3, '0') + '° · ' + vw + '×' + vh;
			q('ts-rotation-badge').title = rot === 180 ? '安装倒置：原始 480×320 帧旋转 180°' : (vh > vw ? '原生竖屏排版；原始 480×320 面板帧软件旋转 ' + rot + '°' : '正常横向排版');
			q('ts-preview-img').alt = '图灵屏实时画面预览（' + vw + '×' + vh + '，旋转 ' + rot + '°）';
			q('ts-preview-meta').textContent = '实际采样 ' + j.cpu.shown + ' 核 · LAN ' + j.net.iface + ' · WAN ' + (wan.iface || '—') + ' · ' + (dk.valid ? dk.mount : '磁盘 —') + ' · ' + new Date().toLocaleTimeString();
			q('ts-m-wanrx').textContent = wan.iface ? fmtRate(wan.rx_bps) : '—';
			q('ts-m-wantx').textContent = wan.iface ? fmtRate(wan.tx_bps) : '—';
			q('ts-m-wanrx').title = wan.iface ? (wan.iface + ' 独立 WAN RX ' + fmtRate(wan.rx_bps)) : 'WAN 卡已关闭，或未找到可用的默认路由接口';
			q('ts-m-wantx').title = wan.iface ? (wan.iface + ' 独立 WAN TX ' + fmtRate(wan.tx_bps)) : 'WAN 卡已关闭，或未找到可用的默认路由接口';
			var members = String(j.net.members || '').split(',').filter(Boolean);
			q('ts-m-lan').textContent = j.net.aggregated ? (j.net.iface + ' 汇总 ' + j.net.member_count + ' 个成员：' + members.join(' / ')) : (j.net.iface + ' 单接口计数（非桥接汇总）');
			q('ts-m-lan').title = j.net.aggregated ? '逐成员读取 rx_bytes/tx_bytes 增量并求和；成员集合变化时重建基线' : '直接读取该接口自己的 rx_bytes/tx_bytes';
			q('ts-m-rx').title = j.net.iface + (j.net.aggregated ? '（' + j.net.member_count + ' 个桥成员汇总）' : '（单接口）') + ' RX ' + fmtRate(j.net.rx_bps);
			q('ts-m-tx').title = j.net.iface + (j.net.aggregated ? '（' + j.net.member_count + ' 个桥成员汇总）' : '（单接口）') + ' TX ' + fmtRate(j.net.tx_bps);
		}
		function refreshPreview(silent) {
			if (previewBusy) return Promise.resolve();
			previewBusy = true;
			var btn = q('ts-refresh'), oldLabel = btn.textContent;
			btn.disabled = true; btn.textContent = '采样中…';
			return safeExec(['preview']).then(function(res) {
				if (res.code !== 0) throw new Error((res.stderr || res.stdout || '采样失败').trim().split(/\r?\n/).slice(-1)[0]);
				var lines = String(res.stdout || '').trim().split(/\r?\n/), j = JSON.parse(lines[lines.length - 1]);
				return fs.read_direct(PREVIEW_PATH, 'blob').then(function(blob) {
					var url = URL.createObjectURL(blob);
					if (previewUrl) URL.revokeObjectURL(previewUrl);
					previewUrl = url;
					q('ts-preview-img').src = url;
					paintPreview(j);
				});
			}).catch(function(err) {
				q('ts-preview-meta').textContent = '预览暂不可用';
				if (!silent) ui.addNotification(null, E('p', {}, '无法生成屏幕预览：' + ((err && err.message) || err)), 'error');
			}).finally(function() { previewBusy = false; btn.disabled = false; btn.textContent = oldLabel; });
		}

		function collect() {
			var brightness = parseInt(q('ts-brightness').value, 10);
			var interval = Number(q('ts-interval').value);
			if (!(brightness >= 0 && brightness <= 100)) throw new Error('亮度必须在 0 到 100 之间。');
			if (!(isFinite(interval) && interval > 0)) throw new Error('刷新间隔必须是大于 0 的秒数。');
			var rf = (latestStatus && latestStatus.refresh) || {}, lim = 0;
			if (!q('ts-delta').checked) lim = (Number(rf.avg_full_refresh_ms) > 0) ? Math.ceil(Number(rf.avg_full_refresh_ms)) : 0;
			else if (Number(rf.measured) && Number(rf.avg_refresh_ms) > 0) lim = Math.ceil(Number(rf.avg_refresh_ms));
			if (lim > 0 && interval * 1000 < lim) throw new Error('刷新间隔 ' + interval + ' s 低于当前实测下限 ' + (lim / 1000).toFixed(3) + ' s（' + (q('ts-delta').checked ? '增量' : '整屏') + '平均渲染+发送耗时）。请调高间隔，或先启用增量刷新并在新测量完成后重试。');
			var temps = q('ts-temp-auto').checked ? [] : boxes.filter(function(b) { return b.checked; }).map(function(b) { return b.getAttribute('data-temp-id'); });
			if (temps.length > 6) throw new Error('最多同时选择 6 个温度来源。');
			return {
				enabled: q('ts-enabled').checked ? '1' : '0',
				brightness: String(brightness),
				interval: String(Math.round(interval * 1000) / 1000),
				iface: q('ts-iface').value || 'auto',
				wan_iface: q('ts-wan-iface').value || 'auto',
				show_wan: q('ts-show-wan').checked ? '1' : '0',
				temp_source: temps.length ? temps.join(',') : 'auto',
				show_memory: q('ts-show-memory').checked ? '1' : '0',
				show_disk: q('ts-show-disk').checked ? '1' : '0',
				disk: q('ts-disk').value || 'auto',
				invert: q('ts-invert').checked ? '1' : '0',
				mirror: q('ts-mirror').checked ? '1' : '0',
				delta: q('ts-delta').checked ? '1' : '0',
				rotation: q('ts-rotation').value || '0',
				port: q('ts-port').value || 'auto'
			};
		}

		var applying = false;
		q('ts-apply').addEventListener('click', function() {
			if (applying) return;
			var cfg;
			try { cfg = collect(); } catch (err) { msg(err.message, 'err'); return; }
			applying = true;
			var btn = this; btn.disabled = true; btn.textContent = '正在保存…'; msg('正在保存配置并重启屏幕服务…', '');
			Object.keys(cfg).forEach(function(k) { uci.set('turing-screen', 'main', k, cfg[k]); });
			/* v2 removed the thread panel; delete v1 keys so the daemon stops warning about them. */
			uci.unset('turing-screen', 'main', 'show_threads');
			uci.unset('turing-screen', 'main', 'top_n');
			uci.save().then(function() {
				btn.textContent = '正在应用…';
				return uci.apply(10);
			}).then(function() {
				/* uci.apply() commits the file and fires procd's config.change trigger, which reloads the service once. Do not call the helper's reload verb here as well (that caused two restarts). Poll the new runtime state instead. */
				btn.textContent = '等待新进程…';
				var tries = 0;
				function waitForApplied() {
					tries++;
					return safeExec(['status']).then(function(res) {
						if (res.code !== 0) throw new Error((res.stderr || res.stdout || '状态读取失败').trim().split(/\r?\n/).slice(-1)[0]);
						var st = parseStatus(res.stdout);
						if (!st) throw new Error('状态读取失败');
						var newPid = st.running && st.pid != null && String(st.pid) != String(initialStatus.pid);
						if (cfg.enabled === '0') {
							if (!st.running) return st;
						} else {
							if (st.running && newPid && st.device) return st;
							/* No panel present: the gated init script intentionally starts no daemon. */
							if (tries >= 3 && !st.running && !(st.usb && st.usb.length)) return st;
						}
						if (tries >= 45) return null;
						return new Promise(function(resolve) { setTimeout(resolve, 200); }).then(waitForApplied);
					});
				}
				return waitForApplied();
			}).then(function(st) {
				if (!st) throw new Error('配置已保存，但等待新屏幕进程超时；请查看系统日志，或重新载入本页确认状态。');
				paintStatus(st);
				if (cfg.enabled === '0') {
					if (st.running) throw new Error('设置已保存，但屏幕服务尚未停止，请稍后重新载入页面确认。');
					initialStatus = st;
					msg('设置已保存 · 屏幕服务已禁用，已释放 USB 串口。', 'ok');
					ui.addNotification(null, E('p', {}, '屏幕设置已保存，屏幕服务已禁用。'), 'info');
				} else if (!st.running) {
					initialStatus = st;
					msg('设置已保存 · 未检测到图灵屏，未启动后台进程；插入 USB 后 hotplug 会自动启动。', 'warn');
					ui.addNotification(null, E('p', {}, '屏幕设置已保存；等待插入 USB 屏幕后自动启动。'), 'warning');
				} else if (st.running && !st.device) {
					initialStatus = st;
					msg('设置已保存 · 服务 PID ' + st.pid + ' 已重启，正在等待可用的屏幕设备。请检查 USB 或高级设置中的串口。', 'warn');
					ui.addNotification(null, E('p', {}, '屏幕设置已保存；服务正在等待可用屏幕。'), 'warning');
				} else {
					initialStatus = st;
					msg('已保存并应用 · 新进程 PID ' + st.pid + ' 正在驱动 /dev/' + st.device, 'ok');
					ui.addNotification(null, E('p', {}, '屏幕设置已保存并应用，新进程已打开屏幕设备。'), 'info');
				}
				return refreshPreview(true);
			}).catch(function(err) {
				msg('应用失败：' + ((err && err.message) || err), 'err');
				ui.addNotification(null, E('p', {}, '应用屏幕设置失败：' + ((err && err.message) || err)), 'error');
			}).finally(function() { applying = false; btn.disabled = false; btn.textContent = '保存并应用'; });
		});
		q('ts-reset').addEventListener('click', function() {
			if (applying) return;
			if (window.confirm('放弃尚未应用的修改并重新载入已保存的配置？')) window.location.reload();
		});
		q('ts-refresh').addEventListener('click', function() { refreshPreview(false); });

		if (initialStatus.running != null) paintStatus(initialStatus);
		else { q('ts-state-sub').textContent = '状态助手不可用'; q('ts-usb').textContent = '读取失败'; }
		syncTemps(null);

		poll.add(function() {
			if (document.hidden) return Promise.resolve();
			return refreshStatus();
		}, 5);
		/* One deferred paint after the browser has attached the node. */
		window.setTimeout(function() { refreshPreview(true); }, 80);

		return root;
	}
});
