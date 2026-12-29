R"PAGE(<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><meta name="theme-color" content="#060e17">
<title>RKFG</title>
<style>
:root{--bg:#060e17;--card:#0e1a26;--line:#1f3041;--soft:#152332;--text:#f5f7fc;--dim:#9ea8ba;--mint:#8bf9c4;--amber:#ffc747;--red:#ff6b66}
*{box-sizing:border-box}[hidden]{display:none!important}
body{margin:0;background:var(--bg);color:var(--text);font:16px/1.4 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;-webkit-tap-highlight-color:transparent}
main{max-width:860px;margin:auto;padding:20px 16px 48px}
header{display:flex;flex-wrap:wrap;align-items:center;gap:10px;margin-bottom:20px}
h1{font-size:22px;letter-spacing:-.5px;margin:0}h1 span{color:var(--mint)}
header small{margin-right:auto}small,.note{color:var(--dim);font-size:13px}
nav{display:flex;background:var(--card);border-radius:12px;padding:4px}
nav button{border:0;background:none;color:var(--dim);padding:8px 14px;border-radius:9px;min-height:40px}
nav button[aria-pressed=true]{background:var(--soft);color:var(--text)}
button{font:600 14px/1.2 inherit;font-family:inherit;color:inherit;cursor:pointer}
button:focus-visible,input:focus-visible,summary:focus-visible{outline:2px solid var(--mint);outline-offset:2px}
button:disabled,input:disabled{opacity:.45;cursor:default}
.page{display:grid;gap:14px}.card{background:var(--card);border-radius:20px;padding:20px}
.card h2{font-size:16px;margin:0}.row{display:flex;justify-content:space-between;align-items:center;gap:12px}
#hero{position:relative;overflow:hidden;padding-bottom:76px}
#fps{font-size:76px;font-weight:700;line-height:1;letter-spacing:-3px;color:var(--mint);font-variant-numeric:tabular-nums}
#unit{color:var(--dim);font-size:18px;margin-left:8px}#mix{display:block;margin-top:8px;min-height:18px}
#title{font-weight:600}#state{display:flex;align-items:center;gap:7px}
#state:before{content:"";width:8px;height:8px;border-radius:50%;background:var(--dim)}#state[data-on="1"]:before{background:var(--mint)}
#hero svg{position:absolute;left:0;bottom:0;width:100%;height:64px}
#tiles{display:grid;grid-template-columns:repeat(3,1fr);gap:14px}
.tile{background:var(--card);border-radius:16px;padding:14px 16px}
.tile b{display:block;font-size:24px;letter-spacing:-.5px;font-variant-numeric:tabular-nums;margin:2px 0}
.tile i{display:block;height:4px;border-radius:2px;background:var(--soft);margin-top:10px;overflow:hidden}
.tile i u{display:block;height:100%;background:var(--mint);border-radius:2px;transition:width .4s}
.warn b{color:var(--amber)}.warn u{background:var(--amber)!important}.hot b{color:var(--red)}.hot u{background:var(--red)!important}
.switch{width:52px;height:32px;border-radius:16px;border:0;background:#2b3d50;position:relative;transition:background .15s;flex:none}
.switch:after{content:"";position:absolute;width:26px;height:26px;border-radius:50%;background:#fff;top:3px;left:3px;transition:transform .15s}
.switch[aria-checked=true]{background:var(--mint)}.switch[aria-checked=true]:after{transform:translateX(20px);background:var(--bg)}
#look{display:grid;grid-template-columns:repeat(auto-fit,minmax(230px,1fr));gap:20px;margin-top:18px}
.label{display:block;margin-bottom:8px}
#ovlCorner{display:grid;grid-template-columns:1fr 1fr;aspect-ratio:16/9;max-width:300px;background:var(--bg);border:2px solid var(--line);border-radius:12px;padding:6px;gap:6px}
#ovlCorner button{border:0;background:none;border-radius:7px;color:var(--dim);font-size:13px;padding:8px;display:flex}
#ovlCorner button:nth-child(even){justify-content:flex-end;text-align:right}#ovlCorner button:nth-child(n+3){align-items:flex-end}
#ovlCorner button[aria-pressed=true]{background:var(--mint);color:var(--bg)}
.seg{display:flex;flex-wrap:wrap;gap:4px;background:var(--bg);border-radius:12px;padding:4px}
.seg button{flex:1 1 auto;border:0;background:none;color:var(--dim);border-radius:9px;padding:10px 8px;min-height:42px}
.seg button[aria-pressed=true]{background:var(--mint);color:var(--bg)}
.field{margin-top:18px}.line{display:flex;justify-content:space-between;align-items:center;gap:12px;margin-top:16px}
input[type=range]{width:100%;accent-color:var(--mint);margin:8px 0 0;height:28px}output{color:var(--mint);font-variant-numeric:tabular-nums}
summary{cursor:pointer;font-weight:600}
#ovlItems{display:flex;flex-wrap:wrap;gap:8px}
#ovlItems button{border:1px solid var(--line);background:none;color:var(--dim);border-radius:20px;padding:0 14px;min-height:40px}
#ovlItems button[aria-pressed=true]{background:var(--soft);border-color:var(--mint);color:var(--text)}
.quick button{background:none;border:0;color:var(--mint);padding:10px 0 10px 14px}
#alert{background:#2c2415;color:#ffd98a;border-radius:14px;padding:12px 16px;margin-bottom:14px;font-size:14px}
footer{display:flex;justify-content:space-between;align-items:center;margin-top:20px}
#stop{background:none;border:0;color:var(--red);padding:12px 0}
@media(max-width:600px){#tiles{grid-template-columns:1fr 1fr}}
@media(max-width:480px){#fps{font-size:64px}nav{width:100%}nav button{flex:1}.card{padding:18px 16px}}
@media(prefers-reduced-motion:reduce){*{transition:none!important}}
</style>
<main>
<header><h1>RK<span>FG</span></h1><small>0.7.1</small><nav><button data-page="dashboard" aria-pressed="true">Dashboard</button><button data-page="framegen" aria-pressed="false">Frame Gen</button><button data-page="upscaler" aria-pressed="false">Upscaler</button></nav></header>
<div id="alert" role="status" hidden></div>
<div class="page" id="dashboard">
<section class="card" id="hero"><div class="row" style="margin-bottom:18px"><span id="title">Connecting…</span><small id="state"></small></div>
<span id="fps">–</span><span id="unit">FPS</span><small id="mix"></small>
<svg viewBox="0 0 300 64" preserveAspectRatio="none" aria-hidden="true"><path id="area" fill="#8bf9c4" opacity=".1"/><path id="graph" fill="none" stroke="#8bf9c4" stroke-width="2" vector-effect="non-scaling-stroke"/></svg></section>
<div id="tiles"></div>
<section class="card"><div class="row"><div><h2>Overlay</h2><span class="note" id="ovlNote"></span></div><button class="switch" role="switch" id="prefEnabled" aria-label="Overlay"></button></div>
<div id="look"><div><small class="label">Position</small><div id="ovlCorner" role="group" aria-label="Overlay position"></div></div>
<div><small class="label">Size</small><div class="seg" id="ovlSize" role="group" aria-label="Overlay size"></div></div>
<div style="grid-column:1/-1"><div class="row quick"><small>Readings</small><span><button id="basic">FPS only</button><button id="all">All</button></span></div><div id="ovlItems" role="group" aria-label="Overlay readings"></div></div></div></section>
</div>
<div class="page" id="framegen" hidden>
<section class="card"><div class="row"><h2>Frame generation</h2><small id="fgText"></small></div><div id="fgMain"></div></section>
<section class="card"><details><summary>Advanced</summary><div id="fgMore"></div></details></section>
</div>
<div class="page" id="upscaler" hidden>
<section class="card"><h2>Upscaler</h2><div id="upMain"></div></section>
<section class="card"><h2>Sharpness</h2><div id="upMore"></div></section>
</div>
<footer><small id="saved"></small><button id="stop">Stop RKFG</button></footer>
</main>
<script>
const el=id=>document.getElementById(id),mk=(tag,cls,text)=>{const e=document.createElement(tag);if(cls)e.className=cls;if(text!=null)e.textContent=text;return e};
const choices=[],switches=[],sliders=[],points=[];
let game=0;/* what has no effect in the game that runs: 1 GTA VI, 2 any other */const NOT={1:['upscale','aq','sharp','dynamic'],2:['upscale','aq','sharp','dynamic','quality','guard','cut']},off=id=>(NOT[game]||[]).includes(id);
let running=false,stopped=false,busy=false;const pending=[];
for(const t of document.querySelectorAll('nav button'))t.onclick=()=>{for(const o of document.querySelectorAll('nav button')){o.setAttribute('aria-pressed',String(o===t));el(o.dataset.page).hidden=o!==t}};
function choice(box,id,values){for(const [v,text] of values){const b=mk('button','',text);b.dataset.val=v;b.onclick=()=>sync(id+'/'+v);box.append(b)}choices.push([box,id])}
function segment(parent,id,title,values){const f=mk('div','field');f.id=id+'Field';f.append(mk('small','label',title));const s=mk('div','seg');s.id=id;s.setAttribute('role','group');s.setAttribute('aria-label',title);f.append(s);el(parent).append(f);choice(s,id,values)}
function toggle(b,id){b.onclick=()=>sync(id+'/'+(b.getAttribute('aria-checked')==='true'?0:1));switches.push([b,id])}
function line(parent,id,title){const l=mk('div','line');l.append(mk('span','',title));const b=mk('button','switch');b.id=id;b.setAttribute('role','switch');b.setAttribute('aria-label',title);l.append(b);el(parent).append(l);toggle(b,id)}
function slider(parent,id,title,min=0,max=100,unit='%',least=()=>min){const f=mk('div','field'),r=mk('div','row'),o=mk('output'),l=mk('label','',title),i=mk('input');i.type='range';i.min=min;i.max=max;i.id=id;f.id=id+'Field';l.htmlFor=id;r.append(l,o);f.append(r,i);el(parent).append(f);
 let edit=false;i.oninput=()=>{edit=true;o.textContent=i.value+unit};i.onchange=()=>{edit=false;sync(id+'/'+i.value)};i.onblur=()=>edit=false;
 sliders.push(s=>{i.disabled=running||off(id);i.min=least(s);if(!edit){i.value=s[id];o.textContent=i.value+unit}})}
choice(el('ovlCorner'),'ovlCorner',[[0,'Top left'],[1,'Top right'],[2,'Bottom left'],[3,'Bottom right']]);
choice(el('ovlSize'),'ovlSize',[[0,'Small'],[1,'Medium'],[2,'Large']]);
const items=['FPS','Frame time','FG split','1% low','CPU load','CPU temp','CPU clock','GPU temp','GPU clock','RAM','VRAM','Fan','Power','SSD temp'];
items.forEach((t,i)=>{const b=mk('button','',t);b.onclick=()=>sync((b.getAttribute('aria-pressed')==='true'?'ovlHide/':'ovlShow/')+i);el('ovlItems').append(b)});
el('basic').onclick=()=>sync('ovlPreset/0');el('all').onclick=()=>sync('ovlPreset/1');
toggle(el('prefEnabled'),'prefEnabled');
segment('fgMain','engine','Method',[['off','Off'],['neural','MihawkGen'],['fsr','FSR 3.1'],['lsfg','LSFG 4']]);
segment('fgMore','mode','Mode',[['fixed','Fixed 2×'],['adaptive','Adaptive']]);
slider('fgMore','target','Target FPS',30,120,'',s=>s.floor||30);
segment('fgMore','quality','Resolution',[[0,'Auto'],[540,'540p'],[720,'720p'],[900,'900p'],[1080,'1080p'],[1440,'1440p']]);
slider('fgMore','guard','Guard strength');line('fgMore','cut','Anti-ghosting');line('fgMore','low','Low latency');line('fgMore','force120','Force 120 Hz');
segment('upMain','upscale','Quality',[[0,'Off'],[1,'Quality'],[2,'Balanced'],[3,'Performance']]);line('upMain','aq','Adjust quality automatically');
slider('upMore','sharp','Strength');line('upMore','dynamic','Dynamic sharpness');
el('stop').onclick=()=>{if(confirm('Stop RKFG?'))sync('stop')};
function alertText(t){el('alert').hidden=!t;el('alert').textContent=t}
function level(v,warn,hot){return v>=hot?'hot':v>=warn?'warn':''}
function tiles(d){const list=[];
 const add=(name,value,note,bar,cls)=>list.push([name,value,note,bar,cls||'']);
 const join=(...a)=>a.filter(Boolean).join(' · ');
 if(d.cpu!=null||d.cpuTemp!=null)add('CPU',d.cpu!=null?Math.round(d.cpu)+'%':d.cpuTemp+' °C',join(d.cpu!=null&&d.cpuTemp!=null&&d.cpuTemp+' °C',d.cpuClock&&(d.cpuClock/1000).toFixed(2)+' GHz'),d.cpu,level(d.cpuTemp||0,80,90));
 if(d.gpuTemp!=null||d.gpuClock!=null)add('GPU',d.gpuTemp!=null?d.gpuTemp+' °C':(d.gpuClock/1000).toFixed(2)+' GHz',d.gpuTemp!=null&&d.gpuClock?(d.gpuClock/1000).toFixed(2)+' GHz':'',null,level(d.gpuTemp||0,80,90));
 if(d.ram!=null)add('RAM',(d.ram/1024).toFixed(1)+' GB','',100*d.ram/d.ramTotal,level(100*d.ram/d.ramTotal,70,90));
 if(d.vram!=null)add('VRAM',(d.vram/1024).toFixed(1)+' GB','',100*d.vram/d.vramTotal,level(100*d.vram/d.vramTotal,70,90));
 if(d.power!=null)add('Power',Math.round(d.power)+' W',d.fan!=null?'Fan '+d.fan+'%':'',d.fan);
 else if(d.fan!=null)add('Fan',d.fan+'%','',d.fan);
 if(d.ssd!=null)add('SSD',d.ssd+' °C','',null,level(d.ssd,55,70));
 const box=el('tiles');box.hidden=!list.length;
 while(box.children.length>list.length)box.lastChild.remove();
 list.forEach(([name,value,note,bar,cls],i)=>{let t=box.children[i];if(!t){t=mk('div');t.append(mk('small'),mk('b'),mk('small'),mk('i'));t.lastChild.append(mk('u'));box.append(t)}
  t.className='tile '+cls;const c=t.children;c[0].textContent=name;c[1].textContent=value;c[2].textContent=note||'\u00a0';c[3].style.visibility=bar==null?'hidden':'';c[3].firstChild.style.width=Math.min(100,bar||0)+'%'})}
function draw(v){if(v>0){points.push(v);if(points.length>60)points.shift()}else points.length=0;
 const top=Math.max(60,...points)*1.15,p=points.map((n,i)=>(300-(points.length-1-i)*300/59).toFixed(1)+' '+(62-58*n/top).toFixed(1));
 el('graph').setAttribute('d',p.length>1?'M'+p.join('L'):'');el('area').setAttribute('d',p.length>1?'M'+p.join('L')+'L300 64L'+p[0].split(' ')[0]+' 64Z':'')}
function show(s,polled){
 running=s.bench===1;game=!s.appTitle||s.appTitle==='PPSA99317'||s.online?0:s.appTitle==='PPSA38500'?1:2;
 const fps=s.online?s.out:s.displayFps>0?s.displayFps:0,name=s.appTitle==='PPSA99317'?'RKFG Test':s.appTitle;
 el('title').textContent=name||(fps>0?'Game running':'No game');
 el('state').dataset.on=fps>0?'1':'0';el('state').textContent=s.online?'Connected':fps>0?(s.displaySource===2?'PrefBar':'Live'):'Waiting';
 el('fps').textContent=fps>0?Math.round(fps):'–';
 el('mix').textContent=s.online&&s.gen>0?s.source+' source + '+s.gen+' generated':s.fgState===2&&s.fgGen>0?s.fgReal+' real + '+s.fgGen+' generated'+(s.displayLow>0?' · 1% low '+Math.round(s.displayLow)+' FPS':''):fps>0?(s.displayMs>0&&!s.online?s.displayMs:1000/fps).toFixed(1)+' ms per frame'+((s.online?s.lowFps:s.displayLow)>0?' · 1% low '+Math.round(s.online?s.lowFps:s.displayLow)+' FPS':''):'';
 if(polled)draw(fps);
 tiles(s.sys||{});
 for(const [box,id] of choices)for(const b of box.children){b.setAttribute('aria-pressed',String(String(s[id])===b.dataset.val));b.disabled=running||off(id)||b.dataset.val==='neural'&&(!s.available||game===2);if(b.dataset.val==='lsfg')b.hidden=!s.ownLsfg&&s.engine!=='lsfg'}
 for(const [b,id] of switches){b.setAttribute('aria-checked',String(!!s[id]));b.disabled=running||off(id)}
 for(const f of sliders)f(s);
 el('fgText').textContent=s.direct?'':s.fgText;el('fgText').style.color=s.fgState===2?'var(--mint)':s.fgState<0?'var(--amber)':'var(--dim)';
 el('prefEnabled').disabled=!!s.direct||!!s.prefLive||s.ovlState===-2;
 [...el('ovlItems').children].forEach((b,i)=>{b.setAttribute('aria-pressed',String(!!(s.ovlItems>>i&1)));b.disabled=running});
 el('ovlNote').textContent=s.prefLive?'PrefBar is running':s.ovlState===-2?'Disabled':s.ovlState===-1&&s.prefEnabled?'Not available':'';
 el('look').hidden=!s.prefEnabled||!!s.prefLive||!!s.direct;
 el('modeField').hidden=el('qualityField').hidden=s.engine==='off';el('targetField').hidden=s.mode!=='adaptive';
 el('saved').textContent=s.saved===-1?'Not saved':'';
 alertText(s.appState===2?'Installing RKFG Test…':
  s.appState===-2?'Close RKFG Test, then load RKFG again.':
  s.appState<0?'RKFG Test could not be installed.':
  '');
}
async function sync(action=''){
 if(stopped)return;if(busy){if(action)pending.push(action);return}busy=true;
 const abort=new AbortController(),timer=setTimeout(()=>abort.abort(),3500);
 try{
  const r=await fetch('/'+(action||'status'),{method:action?'POST':'GET',headers:{'X-RKFG':'panel'},signal:abort.signal,cache:'no-store'});
  if(!r.ok)throw Error();const s=await r.json();
  if(action==='stop'){stopped=true;alertText('RKFG stopped.');document.querySelectorAll('button,input').forEach(b=>b.disabled=true);return}
  show(s,!action);
 }catch(e){alertText('No connection');el('state').dataset.on='0';el('state').textContent='Offline'}
 finally{clearTimeout(timer);busy=false;if(pending.length)sync(pending.shift())}
}
sync();setInterval(()=>{if(!document.hidden)sync()},1000);
</script></html>)PAGE"
