// Static assertions for the v4.0.0-preview rotation/time deliverables. Run: node tests/assert_v4_preview.mjs
import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
const dir = path.resolve(process.argv[2] || 'turing-screen/tests/output-v4-preview');
const rd = n => JSON.parse(fs.readFileSync(path.join(dir, n + '.json'), 'utf8'));
const txt = n => fs.readFileSync(path.join(dir, n), 'utf8');
const lines = []; let fails = 0;
function ok(cond, msg) { lines.push((cond ? 'PASS ' : 'FAIL ') + msg); if (!cond) fails++; }
const png = async n => { const b=fs.readFileSync(path.join(dir,n)); return { b, w:b.readUInt32BE(16), h:b.readUInt32BE(20), sig:b.subarray(0,8).toString('hex')==='89504e470d0a1a0a' }; };
const FR=[1800,1500,2000,1200,1600,1400,2100,1100];
const six=['hwmon0/temp1_input','hwmon0/temp2_input','hwmon1/temp1_input','hwmon2/temp1_input','thermal_zone0','thermal_zone1'];
for (const r of [0,90,180,270]) {
  const j=rd('rot-'+r), wantW=(r===90||r===270)?320:480, wantH=(r===90||r===270)?480:320;
  ok(j.rotation===r&&j.view_width===wantW&&j.view_height===wantH,`rotation ${r}: JSON advertises ${wantW}x${wantH} logical view`);
  ok(j.hostname==='openwrt-fixture'&&j.cpu.ncpu===4&&j.cpu.shown===4&&j.cpu.cores.length===4,`rotation ${r}: all four cores sampled`);
  ok(j.cpu.cores.every((c,i)=>c.freq_mhz===FR[i]&&c.usage>=0&&c.usage<=100),`rotation ${r}: per-core usage/frequency retained`);
  ok(j.temps.length===6&&j.temps.map(t=>t.id).join(',')===six.join(','),`rotation ${r}: all six temperature sources in requested order`);
  ok(!('threads' in j)&&!('page_first' in j.cpu),`rotation ${r}: removed thread display / CPU paging fields absent`);
  ok(j.mem.total_kb===251936&&j.disk.valid===1&&j.disk.mount==='/overlay'&&j.net.iface==='wan'&&j.net.link_mbps===100,`rotation ${r}: memory, disk, network retained`);
  const v=await png('rot-'+r+'.png'); ok(v.sig&&v.w===wantW&&v.h===wantH,`rotation ${r}: upright PNG ${v.w}x${v.h}`);
  const raw=await png('rot-'+r+'-raw.png'); ok(raw.sig&&raw.w===480&&raw.h===320&&raw.b.length===461223,`rotation ${r}: panel-facing raw PNG always 480x320`);
  const legacy=await png('rot-'+r+'-view.png').catch(()=>null); if(legacy) ok(legacy.w===wantW&&legacy.h===wantH,`rotation ${r}: alternate view PNG available`);
}
for (const n of [1,2,4,6,8]) {
  const j=rd('portrait-core'+n), exp=n===2?[18,92]:[62,23,87,5,45,71,100,12].slice(0,n); // 2-core fixture intentionally uses green/red contrast values
  ok(j.rotation===90&&j.view_width===320&&j.view_height===480&&j.cpu.ncpu===n&&j.cpu.shown===n&&j.cpu.cores.length===n,`portrait ${n}C: JSON/view reports all ${n} cores, no paging`);
  ok(j.cpu.cores.every((c,i)=>Math.abs(c.usage-exp[i])<=5.0&&c.freq_mhz===FR[i]),`portrait ${n}C: per-core usage/freq values match fixture`);
  ok(j.temps.length===6&&j.temps.map(t=>t.short_label).join('|')==='CPU PKG|CPU Core 0|CPU|tmp102|CPU TZ|WiFi TZ',`portrait ${n}C: six short temperature labels retained`);
  const v=await png('portrait-core'+n+'.png'); ok(v.sig&&v.w===320&&v.h===480,`portrait ${n}C: upright PNG 320x480`);
  const raw=await png('portrait-core'+n+'-raw.png'); ok(raw.sig&&raw.w===480&&raw.h===320,`portrait ${n}C: raw PNG 480x320`);
}
for(let n=1;n<=5;n++){ const j=rd('portrait-temp'+n), v=await png('portrait-temp'+n+'.png'); ok(j.temps.length===n&&j.temps.map(t=>t.id).join(',')===six.slice(0,n).join(',')&&v.w===320&&v.h===480,`portrait temp count ${n}: ordered auto-layout input and 320x480 view`); }
for(const n of ['portrait-four-nostats','portrait-four-memonly','portrait-four-diskonly']){ const j=rd(n),v=await png(n+'.png'); ok(j.temps.length===6&&j.cpu.cores.length===4&&j.rotation===90&&v.w===320&&v.h===480,`${n}: layout produced with four cores + six temps`); }
ok(rd('cfg-rotation270').rotation===270&&rd('cfg-rotation270').view_width===320, 'UCI option rotation 270 parsed');
ok(rd('cfg-rotation-invalid').rotation===0&&txt('cfg-rotation-invalid.err.txt').includes("invalid rotation value '45' ignored"), 'invalid UCI rotation warned and safely defaulted to 0');
ok(rd('cfg-rotation-legacy').rotation===0, 'config lacking rotation defaults to 0');
ok(fs.statSync(path.join(dir,'cli-rotation-invalid.json')).size===0&&txt('cli-rotation-invalid.err.txt').includes("invalid rotation '45'"), 'invalid --rotation rejected (exit 2, no output)');
ok(rd('cli-rotation-valid').rotation===180&&rd('cli-rotation-valid').view_height===320, 'CLI --rotation 180 overrides legacy config');
ok(txt('tz-checks.txt').includes('RESULT: TZ TESTS PASSED (0 failures)')&&txt('tz-checks.txt').split('\n').filter(l=>l.trimEnd().endsWith(' PASS')).length===4,'TZ harness: CST-8, UTC, EST winter, switch-back all pass');
ok(txt('rotation-pixel-checks.txt').includes('ROTATION PIXEL TESTS PASSED')&&txt('rotation-pixel-checks.txt').includes('mismatch=0'),'Pillow: every raw frame inverse-transforms exactly to upright view');
ok((txt('threshold-checks.txt').match(/^PASS/gm)||[]).length===42 && txt('threshold-checks.txt').includes('RESULT: ALL THRESHOLD AND RENDER CHECKS PASSED (0 failures)'),'threshold/single-bar pixel harness: 42 PASS, 0 failures');
ok(txt('delta-render-test.txt').includes('DELTA TEST PASSED: all checks OK'),'delta geometry + rendered-frame regression passed');
lines.push('SUMMARY '+lines.filter(x=>x.startsWith('PASS ')).length+' PASS, '+fails+' FAIL');
lines.push(fails ? 'FAILED' : 'ALL V4 ASSERTIONS PASSED');
fs.writeFileSync(path.join(dir,'assertions.txt'),lines.join('\n')+'\n'); console.log(lines.slice(-4).join('\n')); process.exit(fails?1:0);