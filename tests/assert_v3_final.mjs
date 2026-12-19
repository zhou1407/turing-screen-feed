// Assertions for the final turing-screen 3.0.0 template, sensor-grid and fallback evidence.
import fs from 'node:fs/promises';
import crypto from 'node:crypto';
const dir = new URL('./output-v3-final/', import.meta.url);
const readJson = async n => JSON.parse(await fs.readFile(new URL(n+'.json',dir),'utf8'));
const passed=[], failed=[]; const ok=(c,m)=>(c?passed:failed).push(m);
const sha=b=>crypto.createHash('sha256').update(b).digest('hex');
const pngOk=b=>b.toString('hex',0,8)==='89504e470d0a1a0a'&&b.readUInt32BE(16)===480&&b.readUInt32BE(20)===320&&b.length===461223;
const manifest={version:'3.0.0',images:{}};
const addImage=async(n,b)=>manifest.images[n]={sha256:sha(b),bytes:b.length,w:480,h:320};
const expected={2:[18,92],4:[62,23,87,5],6:[62,23,87,5,45,71],8:[62,23,87,5,45,71,100,12]};
const freqs=[1800,1500,2000,1200,1600,1400,2100,1100];
for(const c of [2,4,6,8]){let n=`template-${c}-core`;let j=await readJson(n);let b=await fs.readFile(new URL(n+'.png',dir));await addImage(n,b);
ok(j.cpu.ncpu===c&&j.cpu.shown===c&&j.cpu.cores.length===c,`${n}: all ${c} CPUs sampled and present in JSON`);
ok(!('first' in j.cpu)&&!('page_first' in j.cpu),`${n}: no paging field in CPU JSON`);
ok(j.cpu.cores.every((x,i)=>Math.abs(x.usage-expected[c][i])<=3.1&&x.freq_mhz===freqs[i]),`${n}: usage/frequency in order: ${j.cpu.cores.map(x=>x.usage+'%/'+x.freq_mhz+'MHz').join(', ')}`);
ok(j.temps.length===2&&j.temps[0].short_label==='CPU PKG'&&j.temps[1].short_label==='tmp102',`${n}: two temperatures retained in footer`);
ok(j.mem.used_pct>0&&j.disk.valid===1&&j.disk.mount==='/overlay'&&j.net.iface==='wan',`${n}: memory, disk and selected interface retained`);
ok(!('threads' in j),`${n}: no thread list`);ok(pngOk(b),`${n}: 480x320 dashboard PNG`);}
let ids=['hwmon0/temp1_input','hwmon0/temp2_input','hwmon1/temp1_input','hwmon2/temp1_input','thermal_zone0','thermal_zone1'];
let shorts=['CPU PKG','CPU Core 0','CPU','tmp102','CPU TZ','WiFi TZ'];let bases=[45,43,51.5,38.25,52,41];
for(let n=1;n<=6;n++){let name=`temps-${n}-row`,j=await readJson(name),b=await fs.readFile(new URL(name+'.png',dir));await addImage(name,b);
ok(j.temps.length===n&&j.temps.map(t=>t.id).join(',')===ids.slice(0,n).join(','),`${name}: ${n} source(s) in requested/JSON order`);
ok(j.temps.map(t=>t.short_label).join('|')===shorts.slice(0,n).join('|'),`${name}: short labels ${shorts.slice(0,n).join('|')}`);
ok(j.temps.every((t,i)=>t.valid===1&&Math.abs(t.temp_c-bases[i])<1.2),`${name}: temperature values ${j.temps.map(t=>t.temp_c).join(', ')}`);
ok(j.temp.id===j.temps[0].id&&j.temp.short_label===j.temps[0].short_label&&j.temp.temp_c===j.temps[0].temp_c,`${name}: legacy temp equals first selected sensor`);
ok(j.cpu.ncpu===4&&j.cpu.cores.length===4&&j.mem.used_pct>0&&j.disk.valid===1&&j.net.iface==='wan',`${name}: other cards intact`);ok(pngOk(b),`${name}: 480x320 PNG`);}
let ov=await readJson('temps-overflow');let ovb=await fs.readFile(new URL('temps-overflow.png',dir));await addImage('temps-overflow',ovb);let ovErr=await fs.readFile(new URL('temps-overflow.err.txt',dir),'utf8');
ok(ov.temps.length===6&&ov.temps.map(t=>t.id).join(',')===ids.join(','),'temps-overflow: first six ids kept in order; seventh not displayed');
ok(ov.temps.every((t,i)=>Math.abs(t.temp_c-bases[i])<1.2),'temps-overflow: six temperature values populated');
ok(ovErr.includes("more than 6 temperature sources; 'hwmon5/temp1_input' ignored"),'temps-overflow: explicit warning names ignored seventh source');
let en=await fs.readFile(new URL('temps-enum.txt',dir),'utf8');
ok(en.split('\n').filter(x=>x.includes(' C  ')).length===7&&en.includes('mock extra')&&en.includes('WiFi TZ'),'enumeration: seven candidates listed with short names for selection');
for(const kind of ['list','comma','one-invalid']){let name=`uci-six-${kind}`,j=await readJson(name),b=await fs.readFile(new URL(name+'.png',dir));await addImage(name,b);
ok(j.net.iface==='wan'&&j.temps.length===6&&j.temps.map(t=>t.id).join(',')===ids.join(','),`${name}: six UCI sources accepted`);
ok(j.temps.every((t,i)=>Math.abs(t.temp_c-bases[i])<1.2),`${name}: readings ${j.temps.map(t=>t.temp_c).join(', ')}`);ok(pngOk(b),`${name}: 480x320 PNG`);}
let e1=await fs.readFile(new URL('uci-six-one-invalid.err.txt',dir),'utf8');ok(e1.includes("temperature source 'not-a-sensor' not found, skipped")&&!e1.includes('more than 6'),'uci-six-one-invalid: warning for skipped invalid, six valid remain');
let ai=await readJson('uci-six-all-invalid'),aib=await fs.readFile(new URL('uci-six-all-invalid.png',dir));let ae=await fs.readFile(new URL('uci-six-all-invalid.err.txt',dir),'utf8');await addImage('uci-six-all-invalid',aib);
ok(ai.temps.length===1&&ai.temps[0].id==='hwmon0/temp1_input'&&ai.temps[0].temp_c>30,'all-invalid: automatic CPU sensor fallback');
ok(ae.includes('no valid temperature source, falling back to auto'),'all-invalid: fallback warning present');
ok(ai.net.iface==='wan'&&ai.cpu.cores.length===4&&ai.disk.valid===1,'all-invalid: rest of dashboard survives');ok(pngOk(aib),'all-invalid: valid PNG');
let bb=await fs.readFile(new URL('boundary-8-core.png',dir));await addImage('boundary-8-core',bb);manifest.boundary={values:[0,39,40,79,80,99,100,50],layout:'8-core template (4x2), synthetic snapshot with exact usage values'}
console.log('PASSED '+passed.length+' FAILED '+failed.length);for(const x of failed)console.log('FAIL '+x);
await fs.writeFile(new URL('assertions.txt',dir),passed.join('\n')+'\n');await fs.writeFile(new URL('manifest.json',dir),JSON.stringify(manifest,null,2));
if(failed.length)process.exit(1);
