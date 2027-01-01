R"PAGE(<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><meta name="theme-color" content="#000">
<title>RKFG</title>
<style>
:root{--bg:#000;--card:#0e1a26;--line:#1f3041;--soft:#152332;--text:#f5f7fc;--dim:#9ea8ba;--mint:#3deb9f;--amber:#ffc747;--red:#ff6b66}
*{box-sizing:border-box}[hidden]{display:none!important}
body{margin:0;background:var(--bg);color:var(--text);font:16px/1.4 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;-webkit-tap-highlight-color:transparent}
main{max-width:860px;margin:auto;padding:20px 16px 48px}
header{display:flex;flex-wrap:wrap;align-items:center;gap:10px;margin-bottom:20px}
h1{font-size:22px;letter-spacing:-.5px;margin:0}h1 span{color:var(--mint)}
header small{margin-right:auto}small,.note{color:var(--dim);font-size:13px}.note.stop{color:var(--red);font-weight:700}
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
#rk{height:14px;margin:0 auto 0 8px}
#stop{background:none;border:0;color:var(--red);padding:12px 0}
@media(max-width:600px){#tiles{grid-template-columns:1fr 1fr}}
@media(max-width:480px){#fps{font-size:64px}nav{width:100%}nav button{flex:1;padding:8px 4px;font-size:13px;white-space:nowrap}.card{padding:18px 16px}}
@media(prefers-reduced-motion:reduce){*{transition:none!important}}
</style>
<main>
<header><h1>RK<span>FG</span></h1><small>0.8.9</small><nav><button data-page="dashboard" aria-pressed="true">Dashboard</button><button data-page="framegen" aria-pressed="false">Frame Gen</button><button data-page="upscaler" aria-pressed="false">Upscaler</button><button data-page="display" aria-pressed="false">Display</button></nav></header>
<div id="alert" role="status" hidden></div>
<div class="page" id="dashboard">
<section class="card" id="hero"><div class="row" style="margin-bottom:18px"><span id="title">Connecting…</span><small id="state"></small></div>
<span id="fps">–</span><span id="unit">FPS</span><small id="mix"></small>
<svg viewBox="0 0 300 64" preserveAspectRatio="none" aria-hidden="true"><path id="area" fill="#3deb9f" opacity=".1"/><path id="graph" fill="none" stroke="#3deb9f" stroke-width="2" vector-effect="non-scaling-stroke"/></svg></section>
<div id="tiles"></div>
<section class="card"><div class="row"><div><h2>Overlay</h2><span class="note" id="ovlNote"></span></div><button class="switch" role="switch" id="ovlOn" aria-label="Overlay"></button></div>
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
<div class="page" id="display" hidden>
<section class="card"><h2>Resolution</h2><div id="dispSize"></div></section>
<section class="card"><h2>Motion blur</h2><div id="dispBlur"></div></section>
</div>
<footer><svg id="rk" viewBox="0 0 401 40" role="img" aria-label="RK Solutions"><path fill="currentColor" d="M374.9 39.8C371 39.3 365.3 37.6 364.3 36.6C364.1 36.3 366.9 29.4 367.4 28.9C367.5 28.8 368.7 29.2 370.1 29.6C374.3 31 378.6 31.5 380.2 30.8C381.8 30.1 381.2 29.4 378.5 28.9C371.2 27.5 368.3 24.8 369.3 20.1C370.8 13.1 380.3 9 391.5 10.7C395.1 11.2 399.7 12.6 400.6 13.4C400.8 13.6 397.9 20.1 397.3 20.7C397.3 20.8 396.3 20.5 395.1 20.0C391.7 18.9 388.1 18.3 386.2 18.5C384 18.8 383.9 20.1 386.1 20.4C394.6 21.5 398.3 25.1 396.6 30.6C394.6 37.3 385.7 41 374.9 39.8ZM118.9 39.6C114.2 39 105.8 36.2 105.8 35.2C105.8 35 109.6 26 109.7 25.9C109.8 25.8 110.7 26.2 111.9 26.6C119 29.5 124.9 30.1 126.8 28.2C128.1 26.9 127.4 26.1 123.8 25.0C116.6 22.6 113.9 20.2 113.7 15.9C113.2 6.4 124.7-0.2 138.8 1.6C142.7 2.1 149.1 4.1 150.1 5.0C150.3 5.2 146.9 13.2 146.5 13.6C146.4 13.7 145.6 13.5 144.7 13.1C138.4 10.6 131.8 10.3 131.3 12.5C131 13.5 131.6 13.9 135.3 14.9C143.3 17.2 146.1 20.6 145 26.5C143.2 35.7 132.3 41.2 118.9 39.6ZM158.9 39.5C149.3 38.3 144.8 32.6 147 24.5C149.4 15.7 157.6 10.4 168.8 10.5C180.8 10.5 186.8 15.9 184.5 24.7C181.9 35 171.3 41.1 158.9 39.5ZM300.4 39.5C288.9 37.6 285 28.8 291.5 19.3C299.8 7.1 324.7 7.3 327 19.6C329.1 31.1 314.9 41.8 300.4 39.5ZM208.1 38.7C203.3 37.2 202.7 33.5 205.8 24.8C206.7 22.4 208.1 18.4 209 15.9L210.7 11.3L217.9 11.3C221.9 11.2 225.2 11.3 225.2 11.3C225.2 11.4 224.6 13.1 223.8 15.2C219.6 26.4 219.3 27.4 219.8 28.3C220.4 29.6 222.7 29.7 224.5 28.5C226.1 27.4 225.8 28.1 230.8 14.4C231.2 13.3 231.7 12.1 231.8 11.8L232 11.2L239.3 11.2L246.5 11.2L245.5 14.0C244.3 17.4 243.5 19.5 240.6 27.5C239.4 30.8 238 34.7 237.5 36.0L236.6 38.5L229.4 38.5C222.6 38.5 222.2 38.5 222.3 38.1C222.6 37.5 223.4 34.7 223.4 34.7C223.3 34.7 222.7 35.2 221.9 35.8C217.8 38.9 212.3 40 208.1 38.7ZM251.1 38.8C248.3 38.2 246.1 36.5 245.4 34.5C244.5 31.8 244.8 30.2 246.9 24.5C248.8 19.4 248.8 19.9 247.1 19.9C246 19.9 245.7 19.8 245.8 19.6C246.9 16.8 248.1 13.8 248.5 12.6L249 11.2L250.5 11.2L252 11.2L255.4 7.7L258.8 4.2L263.9 4.2L269 4.2L268.7 5.0C268.5 5.5 268 7 267.4 8.5C266.9 9.9 266.5 11.1 266.5 11.1C266.5 11.2 268 11.2 269.8 11.3L273.2 11.3L271.6 15.6L270 19.9L266.7 19.9L263.3 19.9L262 23.5C260 29.3 260.5 30.5 264.9 29.5C265.8 29.3 266.5 29.2 266.6 29.3C266.7 29.4 264 36.7 263.6 37.4C262.7 38.7 254.8 39.6 251.1 38.8ZM0.1 38.0C0.3 37.4 1.4 34.6 5 24.9C6.8 20.2 9.3 13.5 10.7 9.9C12 6.4 13.2 3.1 13.4 2.7L13.7 1.9L25.9 1.9C42.8 1.9 45.4 2.3 48.6 5.3C54 10.4 48.7 21.9 39.4 25.2C37.8 25.8 37.4 24.5 42.2 35.1C42.8 36.5 43.4 37.9 43.5 38.1C43.6 38.5 43.4 38.5 34.7 38.5L25.7 38.5L24 34.1C23 31.7 22.1 29.3 21.9 28.7C21.1 26.4 20.8 26.9 17.9 34.4L16.4 38.4L8.2 38.5L-0 38.5L0.1 38.0ZM44.7 38.3C44.7 38.3 45.8 35 47.2 31.1C48.6 27.2 50.6 21.8 51.5 19.2C52.5 16.5 54 12.4 54.8 10.2C55.6 7.9 56.6 5.2 57 4.2C57.3 3.2 57.7 2.3 57.8 2.2C58.1 1.8 73.7 1.8 73.7 2.2C73.7 2.3 73.1 4 72.4 5.8C70.8 10.3 69.8 13.3 69.9 13.5C70 13.6 77 7.4 80.7 3.9L82.9 1.9L91.6 1.9L100.4 1.9L99 3.2C96.7 5.4 90.9 10.6 84.6 16.2C82.7 17.9 81.1 19.3 81.1 19.4C81.1 19.5 83.2 23.7 85.8 28.9C88.4 34.1 90.6 38.3 90.6 38.4C90.6 38.5 86.5 38.5 81.4 38.5L72.3 38.5L70.7 35.0C69.9 33 68.5 30 67.8 28.2C66.1 24.4 66.2 24.5 65.4 26.6C65.1 27.5 63.9 30.6 62.8 33.4L60.9 38.5L52.8 38.5C48.3 38.5 44.7 38.4 44.7 38.3ZM182.4 38.4C182.4 38.3 183.4 35.4 184.7 32.0C189.4 18.8 192.9 8.8 194.7 3.6L195.6 0.9L203 0.8C207.8 0.8 210.4 0.8 210.4 1.0C210.4 1.2 209.9 2.5 198.2 34.9L196.9 38.5L189.7 38.5C185.7 38.5 182.4 38.4 182.4 38.4ZM266.7 38.4C266.7 38.1 267.9 34.6 269.5 30.2C270.9 26.4 272.6 21.7 275.1 14.8L276.4 11.3L283.7 11.3C287.7 11.2 291 11.2 291 11.3C291 11.4 287.7 20.6 286 25.1C285.3 27.2 284.3 29.7 284 30.6C283.7 31.5 282.9 33.7 282.3 35.3L281.1 38.4L273.9 38.5C269.9 38.5 266.7 38.4 266.7 38.4ZM324.4 38.4C324.4 38.4 325.5 35.6 326.7 32.2C327.9 28.9 329.5 24.6 330.2 22.8C330.8 20.9 332 17.8 332.7 15.9C333.4 13.9 334 12.1 334.1 11.8L334.2 11.2L341.4 11.2C345.3 11.2 348.6 11.2 348.6 11.3C348.6 11.3 348.4 11.9 348.2 12.5C347.3 15 347.3 14.9 349.5 13.5C357 8.5 365.9 9.7 367 15.9C367.5 18.6 367 20.4 361.6 34.8L360.3 38.4L353 38.5C349.1 38.5 345.8 38.4 345.8 38.4C345.8 38.3 346.7 35.8 347.8 32.8C352.2 21.3 352.3 20.7 349.5 20.4C347 20.1 345.3 21.7 343.9 25.6C343.1 28.1 339.9 36.7 339.4 37.9L339.2 38.5L331.8 38.5C327.8 38.5 324.4 38.5 324.4 38.4ZM166.4 29.1C169.8 27.2 171.2 22 168.8 20.5C165.9 18.8 161.4 22.3 161.1 26.5C160.9 29.5 163.6 30.8 166.4 29.1ZM308.3 29.2C310.1 28.3 311.8 25.8 312.1 23.7C312.8 18.7 306.2 19 303.9 24.0C301.9 28.2 304.5 31.2 308.3 29.2ZM30.8 17.6C32.3 16.9 32.8 16.3 33.4 15.0C34.7 12.2 33.3 11 29 11.0C26.5 11 26.7 10.9 25.6 13.8C25.2 15 24.6 16.5 24.4 17.1L23.9 18.2L26.7 18.2C29.4 18.2 29.6 18.2 30.8 17.6ZM280.8 8.7C277.7 7.9 277.3 4.7 279.9 1.9C282-0.3 291.7-0.7 293.5 1.4C294.6 2.6 293.3 6.2 291.4 7.5C289.6 8.7 283.7 9.4 280.8 8.7Z"/></svg><small id="saved"></small><button id="stop">Stop RKFG</button></footer>
</main>
<script>
const el=id=>document.getElementById(id),mk=(tag,cls,text)=>{const e=document.createElement(tag);if(cls)e.className=cls;if(text!=null)e.textContent=text;return e};
const choices=[],switches=[],sliders=[],points=[];
let game=0,none=true;/* what has no effect: in a game (1), in RKFG Test (2), without frame generation */const NOT=['upscale','aq','sharp','dynamic'],off=id=>game===1&&NOT.includes(id)||game===2&&id==='blur'||none&&(id==='quality'||id==='blur');
let running=false,stopped=false,busy=false;const pending=[];
for(const t of document.querySelectorAll('nav button'))t.onclick=()=>{for(const o of document.querySelectorAll('nav button')){o.setAttribute('aria-pressed',String(o===t));el(o.dataset.page).hidden=o!==t}};
function choice(box,id,values){for(const [v,text] of values){const b=mk('button','',text);b.dataset.val=v;b.onclick=()=>sync(id+'/'+v);box.append(b)}choices.push([box,id])}
function segment(parent,id,title,values){const f=mk('div','field');f.id=id+'Field';if(title)f.append(mk('small','label',title));const s=mk('div','seg');s.id=id;s.setAttribute('role','group');s.setAttribute('aria-label',title||id);f.append(s);el(parent).append(f);choice(s,id,values)}
function toggle(b,id){b.onclick=()=>sync(id+'/'+(b.getAttribute('aria-checked')==='true'?0:1));switches.push([b,id])}
function line(parent,id,title){const l=mk('div','line');l.append(mk('span','',title));const b=mk('button','switch');b.id=id;b.setAttribute('role','switch');b.setAttribute('aria-label',title);l.append(b);el(parent).append(l);toggle(b,id)}
function slider(parent,id,title,min=0,max=100,unit='%'){const f=mk('div','field'),r=mk('div','row'),o=mk('output'),l=mk('label','',title),i=mk('input');i.type='range';i.min=min;i.max=max;i.id=id;f.id=id+'Field';l.htmlFor=id;r.append(l,o);f.append(r,i);el(parent).append(f);
 let edit=false;i.oninput=()=>{edit=true;o.textContent=i.value+unit};i.onchange=()=>{edit=false;sync(id+'/'+i.value)};i.onblur=()=>edit=false;
 sliders.push(s=>{i.disabled=running||off(id);if(!edit){i.value=s[id];o.textContent=i.value+unit}})}
choice(el('ovlCorner'),'ovlCorner',[[0,'Top left'],[1,'Top right'],[2,'Bottom left'],[3,'Bottom right']]);
choice(el('ovlSize'),'ovlSize',[[0,'Small'],[1,'Medium'],[2,'Large']]);
const items=['FPS','Frame time','FG split','1% low','CPU load','CPU temp','CPU clock','GPU temp','GPU clock','RAM','VRAM','Fan','Power','SSD temp'];
items.forEach((t,i)=>{const b=mk('button','',t);b.onclick=()=>sync((b.getAttribute('aria-pressed')==='true'?'ovlHide/':'ovlShow/')+i);el('ovlItems').append(b)});
el('basic').onclick=()=>sync('ovlPreset/0');el('all').onclick=()=>sync('ovlPreset/1');
toggle(el('ovlOn'),'ovlOn');
segment('fgMain','engine','Method',[['off','Off'],['neural','MihawkGen'],['fsr','FSR 3.1'],['lsfg','LSFG 4']]);
segment('fgMain','mode','Mode',[['fixed','Fixed'],['adaptive','Adaptive']]);
segment('fgMain','target','',[[60,''],[90,''],[120,'']]);
slider('fgMore','guard','Guard strength');line('fgMore','low','Low latency');line('fgMore','force120','Force 120 Hz');
segment('dispSize','quality','',[[0,'Original'],[540,'540p'],[720,'720p'],[900,'900p'],[1080,'1080p']]);
segment('dispBlur','blur','',[[0,'Off'],[1,'Low'],[2,'Medium'],[3,'High']]);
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
 running=s.bench===1;game=s.online||s.appTitle==='PPSA99317'?2:s.appTitle?1:0;none=s.engine==='off';
 const fps=s.online?s.out:s.displayFps>0?s.displayFps:0,name=s.appTitle==='PPSA99317'?'RKFG Test':s.appTitle;
 el('title').textContent=name||(fps>0?'Game running':'No game');
 el('state').dataset.on=fps>0?'1':'0';el('state').textContent=s.online?'Connected':fps>0?'Live':'Waiting';
 el('fps').textContent=fps>0?Math.round(fps):'–';
 el('mix').textContent=s.online&&s.gen>0?s.source+' source + '+s.gen+' generated':s.fgState===2&&s.fgGen>0?s.fgReal+' real + '+s.fgGen+' generated'+(s.displayLow>0?' · 1% low '+Math.round(s.displayLow)+' FPS':''):fps>0?(s.displayMs>0&&!s.online?s.displayMs:1000/fps).toFixed(1)+' ms per frame'+((s.online?s.lowFps:s.displayLow)>0?' · 1% low '+Math.round(s.online?s.lowFps:s.displayLow)+' FPS':''):'';
 if(polled)draw(fps);
 tiles(s.sys||{});
 for(const [box,id] of choices)for(const b of box.children){b.setAttribute('aria-pressed',String(String(s[id])===b.dataset.val));b.disabled=running||off(id)||b.dataset.val==='neural'&&!s.available;if(b.dataset.val==='lsfg')b.hidden=!s.ownLsfg&&s.engine!=='lsfg'}
 for(const [b,id] of switches){b.setAttribute('aria-checked',String(!!s[id]));b.disabled=running||off(id)}
 for(const f of sliders)f(s);
 el('fgText').textContent=s.direct?'':s.fgText;el('fgText').style.color=s.fgState===2?'var(--mint)':s.fgState<0?'var(--amber)':'var(--dim)';
 el('ovlOn').disabled=!!s.direct||!!s.otherOverlay||s.ovlState===-2;
 [...el('ovlItems').children].forEach((b,i)=>{b.setAttribute('aria-pressed',String(!!(s.ovlItems>>i&1)));b.disabled=running});
 el('ovlNote').textContent=s.otherOverlay?'PREFBAR ACTIVE - KILL THE PROCESS':s.ovlState===-2?'Disabled':s.ovlState===-1&&s.ovlOn?'Not available':'';
 el('ovlNote').classList.toggle('stop',!!s.otherOverlay);
 el('look').hidden=!s.ovlOn||!!s.otherOverlay||!!s.direct;
 el('modeField').hidden=s.engine==='off';el('targetField').hidden=s.engine==='off';for(const b of el('target').children)b.textContent=s.mode==='adaptive'?b.dataset.val+' FPS':b.dataset.val/30+'×';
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
