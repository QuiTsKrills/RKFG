R"PAGE(<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>RKFG</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#101416;color:#f6faf8;font:16px system-ui,sans-serif}
main{width:min(100%,520px);margin:auto;padding:28px 16px}header,.row{display:flex;justify-content:space-between;align-items:center}
header{margin:0 4px 24px;font-size:25px;letter-spacing:-1px}b span,#out,#ratio{color:#8bf9c4}
small,label{color:#afc0c2;font-size:14px;letter-spacing:0}
section{border-radius:18px;background:#1a2225;padding:18px;margin-top:12px;border:1px solid #2c373c}
.group{display:flex;gap:6px;margin:9px 0 18px}.group:last-child{margin-bottom:0}
button{flex:1;padding:13px 2px;border-radius:11px;font:600 14px system-ui;color:inherit;background:#283439;border:1px solid #405155;cursor:pointer}
button[aria-pressed=true]{background:#8bf9c4;color:#101916;border-color:transparent}
button:disabled{opacity:.55;cursor:default}#out{font-size:38px;letter-spacing:-1px}output{font-variant-numeric:tabular-nums}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:12px;margin-top:12px}.grid output{display:block;font-size:19px}
#msg{color:#ffd695;font-size:14px}svg{width:100%;height:44px;margin-top:6px}
[hidden]{display:none!important}input{width:100%;accent-color:#8bf9c4;margin:16px 0 22px}
nav button{font-size:clamp(11px,3.3vw,14px)}.group{flex-wrap:wrap}
#go{width:100%;margin-top:20px}#state{color:#8bf9c4}
#msg{padding-top:12px}.slider{color:#8bf9c4}
#upscale .group{display:grid;grid-template-columns:1fr 1fr}
#controls,#extra,#miniSlot,#scaling{display:grid;gap:17px}
#monitor b{font-size:18px}#monitor .grid{margin:18px 0;gap:20px 10px}
#monitor output{margin-top:4px}meter{width:100%;height:8px;accent-color:#8bf9c4}
meter::-webkit-meter-bar{background:#324341;border:0}meter::-webkit-meter-optimum-value{background:#8bf9c4}
#summary{padding-top:18px}button:focus-visible{outline:2px solid white;outline-offset:2px}
@media(max-width:470px){nav.group{display:grid;grid-template-columns:repeat(6,1fr)}nav button{grid-column:span 2}nav button:nth-child(n+4){grid-column:span 3}nav button{font-size:13px}section{padding:14px}}
#status{font-size:13px;color:#8bf9c4}#status[data-wait="1"]{color:#c1cac7}
#stop{width:100%;margin-top:22px;background:transparent;color:#ffb5a7}
#scaling{margin-bottom:20px}#msg:empty{display:none}
#preview,#movie{width:100%;display:block;border-radius:12px;aspect-ratio:16/9;object-fit:contain;background:#090e10;margin:12px 0}
#frameLabel{color:#8bf9c4;font-variant-numeric:tabular-nums}
#frameInfo,#sourceHint{display:block;margin-top:8px;line-height:1.45}
#movieArea button{font-size:13px}#preview{image-rendering:auto}
#statsTitle{margin-top:16px;font-size:12px;color:#acc3b9}
#quality .group{display:grid;grid-template-columns:repeat(3,1fr)}</style><main><header><b>RK<span>FG</span></b><small>0.3.5</small></header>
<nav class="group"><button data-page="dash" aria-pressed="true">Dashboard</button><button data-page="fg">FRAME GEN</button><button data-page="scale">UPSCALE</button><button data-page="monitor">Monitor</button><button data-page="benchpage">Benchmark</button></nav>
<div id="status" role="status">Connecting…</div><small id="saveInfo"></small><section id="dash"><div class="row" style="margin-bottom:12px"><b id="appName">Application</b><small id="overlayBadge">Off</small></div><div id="installer" hidden><b>RKFG Test</b><p id="installInfo"></p><a id="library" style="color:#8bf9c4" target="_blank" rel="noopener noreferrer">Open ShadowMountPlus</a></div><div class="row"><b id="frameLabel">Frame source</b><small id="frameSize"></small></div>
<canvas hidden width="192" height="108" id="preview"></canvas>
<small id="frameInfo" role="status"></small>
<div id="movieArea" hidden><video muted playsinline controls id="movie" hidden></video>
<input type="file" id="file" accept="video/*" hidden>
<div class="group"><button id="openFile">Open video</button><button id="share" hidden>Share window</button><button id="endMovie" hidden>Close</button></div>
<small id="sourceHint">Local playback. Your video stays on this device.</small></div>
<div id="statsTitle">Output</div><div class="row"><output id="out">– FPS</output><output id="ratio">–</output></div>
<svg viewBox="0 0 300 44" preserveAspectRatio="none" aria-label="Output FPS"><polyline id="graph" stroke="#8bf9c4" fill="none" stroke-width="2"/></svg>
<div class="grid"><div><small>Source</small><output id="source">–</output></div><div><small>Generated</small><output id="gen">–</output></div>
<div><small id="gpuTitle">GPU · FG</small><output id="ms">–</output></div><div><small>Model memory</small><output id="mem">–</output></div></div><div class="row"><small id="summary"></small></div></section>
<div id="fg" hidden><section id="controls"></section>
<section><div class="row"><label for="guard">Guard strength</label><output class="slider" id="guardText"></output></div><input id="guard" type="range" min="0" max="100">
<div id="extra"></div></section></div>
<section id="scale" hidden><div id="scaling"></div><div class="row"><label for="sharp">Sharpness</label><output class="slider" id="sharpText"></output></div><input id="sharp" type="range" min="0" max="100"></section>
<section id="monitor" hidden><div class="row"><b id="monitorApp">Application</b><small id="overlayState">Off</small></div><div class="grid" style="margin-bottom:20px"><div><small>Output</small><output id="monitorFPS">–</output></div><div><small>Source + FG</small><output id="monitorMix">–</output></div></div><div class="row"><b>RKFG</b><small>Performance</small></div>
<div class="grid">
<div><small>Submitted</small><output id="submits">–</output></div>
<div><small id="owner">Controller CPU</small><output id="service">–</output></div>
<div><small id="cpuName">CPU · RKFG</small><output id="cpu">–</output></div>
<div><small>GPU frame budget</small><output id="gpuBudget">–</output><meter hidden id="budget" min="0" max="100" aria-label="GPU frame budget"></meter></div>
<div><small>RAM · heap</small><output id="ram">–</output></div>
<div><small>Peak heap</small><output id="peak">–</output></div>
<div><small>GPU frame time</small><output id="gpuMs">–</output></div>
<div><small>1% low</small><output id="lowFps">–</output></div>
<div><small>CPU time per frame</small><output id="cpuMs">–</output></div>
<div><small>Pacing delay</small><output id="paceMs">–</output></div>
<div><small>Low latency</small><output id="lowActive">–</output></div>
<div><small>Buffer wait</small><output id="waitMs">–</output></div></div><div id="miniSlot"></div><small id="prefInfo"></small><a id="openMonitor" href="#monitor" target="_blank" rel="noopener" style="color:#8bf9c4;display:block;margin-top:16px">Open separate monitor</a><button id="stop">Stop controller</button></section>
<section id="benchpage" hidden><div class="row"><b>Benchmark</b><output id="state">12 s</output></div>
<div class="grid"><div><small>Average FPS</small><output id="avg">–</output></div><div><small>Average FG time</small><output id="gpu">–</output></div>
<div><small>Frame time deviation</small><output id="jitter">–</output></div><div><small>Longest frame</small><output id="worst">–</output></div></div>
<button id="go">Start</button></section><div id="msg" role="status"></div></main>
<script>
const el=id=>document.getElementById(id), lines=[], controls=el('controls');
const tabs=document.querySelectorAll('nav button'),groups=[],sliders=['sharp','guard'];
for(const tab of tabs)tab.onclick=()=>{for(const t of tabs){
 el(t.dataset.page).hidden=t!==tab;t.setAttribute('aria-pressed',String(t===tab))}};
if(location.hash==='#monitor'){
 document.querySelector('[data-page="monitor"]').click();
 for(const e of [document.querySelector('nav'),el('stop'),el('saveInfo'),el('openMonitor')])e.hidden=true;
}
let running=false,stopped=false;
el('stop').onclick=()=>{if(confirm('Stop the RKFG controller?'))sync('stop')};
el('go').onclick=()=>sync('test/'+(running?'stop':'start'));
for(const k of sliders){
 const a=el(k);
 a.oninput=()=>{a.dataset.edit='yes';el(k+'Text').textContent=a.value+'%'};
 a.onchange=()=>{a.dataset.edit='';sync(k+'/'+a.value)};
 a.onblur=()=>a.dataset.edit='';
}
for(const [id,title,values] of [
 ['cut','Anti-Ghosting',{0:'Off',1:'On'}],
 ['engine','Frame Gen',{off:'OFF',neural:'MihawkGen',fsr:'FSR 3.1'}],
 ['mode','Mode',{fixed:'FIXED 2×',adaptive:'ADAPTIVE'}],
 ['base','Base FPS',{30:30,40:40,60:60}],['target','Target FPS',{60:60,90:90,120:120}],
 ['upscale','FSR 3.1 · Upscaling',{0:'Off',1:'Quality',2:'Balanced',3:'Performance'}],
 ['aq','Adaptive Quality',{0:'Fixed',1:'Auto'}],['dynamic','Dynamic sharpness',{0:'Off',1:'On'}],['low','Low latency',{0:'Off',1:'On'}],
 ['prefEnabled','Game FPS · Top right',{0:'Off',1:'On'}],['mini','RKFG Test overlay',{0:'Off',1:'On'}],['quality','Processing resolution',{0:'Auto',540:'540p',720:'720p',900:'900p',1080:'1080p',1440:'1440p*'}]]){
 const row=document.createElement('div');row.id=id;
 row.innerHTML='<small>'+title+'</small><div class="group" role="group" aria-label="'+title+'"></div>';
 for(const [value,text] of Object.entries(values)){
  const b=document.createElement('button');b.textContent=text;b.dataset.val=value;
  b.onclick=()=>sync(id+'/'+value);row.lastChild.append(b);
 }
 groups.push(row);
 ((id==='mini'||id==='prefEnabled')?el('miniSlot'):['upscale','aq','dynamic'].includes(id)?el('scaling'):['low','cut'].includes(id)?el('extra'):controls).append(row);
}
const canvas=el('preview'),ctx=canvas.getContext('2d'),movie=el('movie');
let pull=false,localURL='',stream=null,epoch=0,localFPS='',online=false;
async function preview(){
 if(pull||stopped||!online||document.hidden||el('dash').hidden||localURL||stream)return;
 pull=true;
 const ac=new AbortController(),timer=setTimeout(()=>ac.abort(),2300);
 try{
  const r=await fetch('/preview',{headers:{'X-RKFG':'panel'},signal:ac.signal,cache:'no-store'});
  if(!online||stream||localURL)return;
  if(r.status===204){canvas.hidden=true;el('frameInfo').textContent='Waiting for a frame…';return}
  if(!r.ok)throw Error();
  const data=new Uint8Array(await r.arrayBuffer());
  if(!online||stream||localURL)return;
  if(data.length!==192*108*3&&data.length!==32*18*3)throw Error();
  canvas.width=data.length===192*108*3?192:32;canvas.height=canvas.width*9/16;
  const image=ctx.createImageData(canvas.width,canvas.height);
  for(let i=0,j=0;i<data.length;i+=3,j+=4){
   image.data[j]=data[i];image.data[j+1]=data[i+1];image.data[j+2]=data[i+2];image.data[j+3]=255;
  }
  ctx.putImageData(image,0,0);canvas.hidden=false;
  el('frameInfo').textContent='Sample #'+r.headers.get('X-Frame')+' · '+canvas.width+' × '+canvas.height;
 }catch{canvas.hidden=true;el('frameInfo').textContent='No recent frame'}
 finally{clearTimeout(timer);pull=false}
}
function endLocal(){
 ++epoch;movie.pause();
 if(stream)stream.getTracks().forEach(t=>t.stop());
 stream=null;movie.srcObject=null;movie.removeAttribute('src');movie.load();
 if(localURL)URL.revokeObjectURL(localURL);
 localURL='';localFPS='';movie.hidden=el('endMovie').hidden=true;
 el('frameInfo').textContent='';el('file').value='';el('out').textContent='– FPS';
}
async function playLocal(){
 const id=++epoch;
 movie.hidden=el('endMovie').hidden=false;canvas.hidden=true;
 el('frameInfo').textContent='Measuring…';el('statsTitle').textContent='Playback FPS';
 try{await movie.play()}catch{if(id===epoch)el('frameInfo').textContent='Unable to play this video.';return}
 if(id!==epoch)return;
 if(!movie.requestVideoFrameCallback){el('frameInfo').textContent='FPS measurement is unavailable.';return}
 let start=0,first=0;
 function sample(t,m){
  if(id!==epoch)return;
  if(!start||t-start>2400||m.presentedFrames<first){start=t;first=m.presentedFrames}
  if(t-start>=800){
   localFPS=((m.presentedFrames-first)*1000/(t-start)).toFixed(1)+' FPS';
   el('out').textContent=localFPS;el('frameInfo').textContent=movie.videoWidth+' × '+movie.videoHeight+' · browser playback';
   start=t;first=m.presentedFrames;
  }
  movie.requestVideoFrameCallback(sample);
 }
 movie.requestVideoFrameCallback(sample);
}
movie.onpause=()=>{localFPS='';el('out').textContent='– FPS'};
el('openFile').onclick=()=>el('file').click();
el('file').onchange=()=>{const f=el('file').files[0];if(!f)return;endLocal();movie.src=localURL=URL.createObjectURL(f);playLocal()};
el('endMovie').onclick=endLocal;
el('share').hidden=!navigator.mediaDevices?.getDisplayMedia;
el('share').onclick=async()=>{endLocal();try{
 const captured=await navigator.mediaDevices.getDisplayMedia({video:true,audio:false});
 if(online||stopped){captured.getTracks().forEach(t=>t.stop());return}
 stream=captured;movie.srcObject=stream;stream.getVideoTracks()[0].onended=endLocal;playLocal()
 }catch{el('frameInfo').textContent='Sharing cancelled.'}};
window.addEventListener('pagehide',endLocal);
setInterval(preview,550);
let busy=false;const pending=[];
async function sync(action=''){
 if(stopped)return;
 if(busy){if(action)pending.push(action);return}
 busy=true;
 const abort=new AbortController(),timer=setTimeout(()=>abort.abort(),3500);
 try{
  const r=await fetch('/'+(action||'status'),{method:action?'POST':'GET',headers:{'X-RKFG':'panel'},signal:abort.signal,cache:'no-store'});
  if(!r.ok)throw Error();
  const s=await r.json();
  if(action==='stop'){endLocal();stopped=true;el('status').textContent='Stopped';document.querySelectorAll('button,input').forEach(b=>b.disabled=true);return}
  el('status').dataset.wait=s.online?'0':'1';
  el('status').textContent=!s.bridge?'Retrying local connection':s.online?'●  '+(s.gameKind===2?'RKFG client':s.gameKind===1?'RKFG Test':'Frame source')+' · Connected':'Waiting for an application';
  const app=s.appTitle==='PPSA99317'?'RKFG Test':s.appTitle||'No title';
  const external=!s.online&&s.displayFps>0;
  const reading=external?s.displayFps.toFixed(1)+' FPS':'–';
  const origin=s.displaySource===2?'PrefBar':'Display flips';
  el('prefEnabled').hidden=!!s.direct;
  const queued=s.prefPending>=0;
  if(queued)s.prefEnabled=s.prefPending;
  el('prefInfo').textContent=s.direct?'':s.prefResult===-2?'Could not save request':s.prefResult<0?'Pending · Check PrefBar on port 8998':queued?'Queued · Waiting for PrefBar':!s.prefLive?'Game overlay requires PrefBar 0.4.2':s.prefResult===1?'Saved · Applies next game session':'PrefBar · Applies next game session';
  const badge=!s.online&&queued?'Overlay queued':!s.online&&s.prefLive?(s.prefEnabled?'PrefBar · Configured':'PrefBar · Off'):!s.mini?'Off':!s.online?'Waiting for client':!s.overlayCapable?'Unsupported':s.overlayFrame?'Overlay active':'Starting overlay';
  el('overlayBadge').textContent=el('overlayState').textContent=badge;
  el('appName').textContent=el('monitorApp').textContent=app;
  el('monitorFPS').textContent=s.online?s.out+' FPS':reading;
  el('monitorMix').textContent=s.online?s.source+' + '+s.gen:external?origin:'–';
  el('monitorMix').previousElementSibling.textContent=external?'Measurement':'Source + FG';
  if(s.detection===2)el('status').textContent='●  '+s.appTitle+' · Connected';
  else if(!s.online&&s.detection===1)el('status').textContent='Title detected · No RKFG client';
  else if(!s.online&&s.detection===3)el('status').textContent='Multiple titles · Waiting for a client';
  else if(!s.online&&s.detection===-1)el('status').textContent='Title lookup unavailable · Waiting for a client';
  if(external){el('status').dataset.wait='0';el('status').textContent=origin+' · '+reading}
  el('saveInfo').textContent=s.direct?'':(s.saved===1?'Settings saved':s.saved===2?'Saving…':s.saved===-1?'Unable to save or load settings':'Default settings');
  el('installer').hidden=!!s.direct||!s.appState;
  const reg={1:'Added to ShadowMountPlus.',2:'Already listed in ShadowMountPlus.',[-1]:'ShadowMountPlus folder not found.',[-2]:'Unable to update ShadowMountPlus.',[-3]:'Another PPSA99317 entry exists.'};
  const info=s.appState===2?'Preparing files…':s.appState===1?'Files ready. '+(reg[s.registration]||'')+' Home screen icon unverified.':s.appState===-2?'PPSA99317 is in use or contains different files.':'File operation failed.';
  el('installInfo').textContent=info+(s.appState<0?' Step '+s.installStep:'')+(s.installErr?' · errno '+s.installErr:'');
  el('library').href='http://'+location.hostname+':10101/';
  el('library').hidden=s.appState!==1;
  const connected=online;online=!!s.online;
  if(online&&(localURL||stream))endLocal();
  el('stop').hidden=!!s.direct||location.hash==='#monitor';
  el('movieArea').hidden=online;
  el('frameLabel').textContent=s.direct?'GPU · source image':online?'GPU · samples':stream?'Shared window':localURL?'Local video':'Frame source';
  el('frameSize').textContent=s.direct?'1920 × 1080':'';
  el('statsTitle').textContent=(localURL||stream)?'Playback FPS':external?origin:'Output FPS';
  if(s.direct)el('status').textContent='●  RKFG · Vulkan';
  if(!online){canvas.hidden=true;if(!stream&&!localURL)el('frameInfo').textContent=''}
  if(s.direct&&!s.readbackOK){el('frameInfo').textContent='GPU readback unavailable.';canvas.hidden=true}
  else if(online&&!connected)preview();
  el('service').textContent=s.direct?(s.out>0?(1000/s.out).toFixed(2)+' ms':'–'):(s.serviceCpu>=0?s.serviceCpu.toFixed(2)+'%':'–');
  el('owner').textContent=s.direct?'Output interval':'Controller CPU';
  el('submits').textContent=online?(s.direct?s.submit:s.out)+' FPS':'–';
  el('go').disabled=!s.online;
  running=s.bench===1;
  el('go').textContent=running?'Stop':'Start';
  el('state').textContent=running?s.left+' s':s.bench===2?'Complete':'12 s';
  el('summary').textContent=!online?'':s.menu?'Menu · native resolution · FG off':({off:'OFF',neural:'MihawkGen',fsr:'FSR 3.1'})[s.engine]+' · '+s.base+' → '+s.rate+' FPS · '+['1080p','720p','635p','540p'][s.upscale];
  for(const [k,unit] of Object.entries({cpu:'%',cpuMs:' ms',paceMs:' ms',gpuBudget:'%',ram:' MiB',peak:' MiB',gpuMs:' ms',lowFps:' FPS'}))
    el(k).textContent=s[k]>=0?s[k].toLocaleString('en-US',{maximumFractionDigits:k==='gpuMs'?2:1})+unit:'–';
  el('cpuName').textContent=s.cpuSource===2?'CPU · main thread':s.cpuSource===1?'CPU · 100% per core':'CPU · unavailable';
  el('lowActive').textContent=!s.online?'–':s.lowActive?'Active':'Off';
  el('waitMs').textContent=s.waitMs>=0?s.waitMs.toFixed(2)+' ms':'–';
  el('budget').hidden=!(s.gpuBudget>=0);el('budget').value=Math.max(0,s.gpuBudget||0);
  el('upscale').firstChild.textContent='Upscaling · FSR 3.1 · '+['1080p','720p → 1080p','635p → 1080p','540p → 1080p'][s.upscale];
  el('sharp').previousElementSibling.firstChild.textContent=s.dynamic?'Sharpness · maximum':'Sharpness';
  for(const k of ['avg','gpu','jitter','worst'])el(k).textContent=s.bench===2&&s[k]>=0?s[k].toFixed(2)+(k==='avg'?' FPS':' ms'):'–';
  for(const k of sliders){
   const a=el(k);a.disabled=running;
   if(!a.dataset.edit){a.value=s[k];el(k+'Text').textContent=s[k]+'%'}
  }
  for(const row of groups)for(const b of row.querySelectorAll('button')){
   b.setAttribute('aria-pressed',String(s[row.id])===b.dataset.val);
   b.disabled=running||b.dataset.val==='neural'&&!s.available;
  }
  el('target').hidden=s.mode!=='adaptive';
  el('quality').hidden=s.engine!=='neural';el('mode').hidden=s.engine!=='neural';
  el('quality').firstChild.textContent='MihawkGen · Processing resolution'+(s.quality===1440?' · Experimental':'')+(s.online?' · '+s.work+'p':'');
  el('statsTitle').textContent=s.menu?'Menu FPS':(localURL||stream)?'Playback FPS':external?origin:'Output FPS';
  el('out').textContent=s.online?s.out+' FPS':localFPS||(external?reading:'– FPS');el('ratio').textContent=!online?'':s.menu?'1×':(s.rate/s.base).toLocaleString('en-US',{maximumFractionDigits:2})+'×';
  el('source').textContent=s.online?s.source+' FPS':'–';el('gen').textContent=s.online?s.gen+' FPS':'–';
  el('gpuTitle').textContent=s.engine==='fsr'&&s.upscale?'GPU · FSR total':'GPU · FG';
  el('ms').textContent=s.ms>0?s.ms.toFixed(2)+' ms':'–';
  el('mem').textContent=s.mib?s.mib+' MiB':'–';
  if(!s.online&&!external){lines.length=0;el('graph').setAttribute('points','')}else if(!action){lines.push(external?s.displayFps:s.out);if(lines.length>51)lines.shift();
   el('graph').setAttribute('points',lines.map((n,i)=>[300-(lines.length-1-i)*6,42-Math.min(n,120)/3].join(',')).join(' '))}
  el('msg').textContent=s.amdError?'The source reported an FSR error.':s.failed?'Unable to change processing resolution.':!s.available?'Model unavailable.':'';
 }catch(e){online=false;canvas.hidden=true;
  for(const id of ['monitorFPS','monitorMix','appName','monitorApp','overlayBadge','overlayState'])el(id).textContent='–';el('out').textContent='– FPS';el('prefEnabled').hidden=true;el('submits').textContent=el('service').textContent='–';el('status').textContent='Controller unavailable';el('budget').hidden=true;el('msg').textContent='Disconnected';el('out').textContent='– FPS';
  for(const id of ['source','gen','ms','mem','ratio','cpu','cpuMs','paceMs','ram','peak','gpuMs','gpuBudget','lowFps','lowActive','waitMs','summary','avg','gpu','jitter','worst'])el(id).textContent='–'}
 finally{clearTimeout(timer);busy=false;if(pending.length)sync(pending.shift())}
}
sync();setInterval(()=>{if(!document.hidden)sync()},1000);
</script></html>)PAGE"
