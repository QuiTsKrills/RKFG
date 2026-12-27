# Csak PC-s teszt, mesterséges időbélyegekkel. Nem része a payloadnak.
import subprocess,socket,struct,json,time,http.client
from playwright.sync_api import sync_playwright,expect
app=subprocess.Popen(['/tmp/controller031'],stdout=subprocess.PIPE,text=True)
try:
 port=int(app.stdout.readline().strip().split()[-1])
 def req(path='status',code=200):
  h=http.client.HTTPConnection('127.0.0.1',port,timeout=4)
  h.request('GET' if path=='status' else 'POST','/'+path,headers={'X-RKFG':'panel'})
  res=h.getresponse();data=res.read();h.close()
  assert res.status==code,(path,res.status)
  return json.loads(data)
 assert not req()['online']
 req('test/start',409);req('path/1',404);req('aq/2',404)
 with sync_playwright() as pw:
  b=pw.chromium.launch(executable_path='/tmp/chromium',args=['--disable-gpu','--no-sandbox'])
  p=b.new_page(viewport={'width':375,'height':810})
  p.goto(f'http://127.0.0.1:{port}/')
  expect(p.locator('#status')).to_contain_text('Waiting for a client')
  def tab(k):
   p.locator('[data-page="'+k+'"]').click(timeout=3000)
   assert p.locator('#'+k).is_visible()
   assert p.evaluate('document.documentElement.scrollWidth<=innerWidth'),k
  def click(k,v):
   a=p.locator('#'+k+' button[data-val="'+v+'"]')
   a.click(timeout=2000)
   expect(a).to_have_attribute('aria-pressed','true')
  tab('fg');click('engine','neural');click('mode','adaptive');click('target','120')
  for q in ['900','1440','0']:click('quality',q)
  assert not p.locator('#upscale').is_visible()
  click('engine','fsr');tab('scale');click('upscale','1');click('aq','1');click('dynamic','1')
  assert not p.locator('#engine').is_visible()
  p.screenshot(path='/tmp/scale20.png')
  for w in [320,375,430,480,1024]:
   p.set_viewport_size({'width':w,'height':820})
   for k in ['dash','fg','scale','monitor','benchpage']:tab(k)
  b.close()
 print('UI OK',flush=True)
 a=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);a.connect(('127.0.0.1',8775));a.settimeout(2)
 seq=0;scale=1
 def frames(n,ms):
  global seq,scale
  for i in range(n):
   seq+=1
   a.send(struct.pack('<IId8f7i4x',0x524b0200,seq,seq/60,ms,2,70,2,50,100,1,1,seq%2,1-seq%2,540,scale,40,0,0))
   conf=struct.unpack('<II12i',a.recv(100))
   assert conf[1]==seq and conf[2:5]==(2,30,60)
   scale=conf[6]
 frames(135,17);assert scale==2
 frames(340,17);assert scale==3
 frames(510,6);assert scale==2
 frames(515,6);assert scale==1
 print('AQ and UDP OK',flush=True)
 assert req('test/start')['bench']==1
 req('upscale/2',409);frames(740,25)
 s=req();assert s['bench']==2 and abs(s['avg']-60)<.1 and scale==1,s
 assert req('upscale/3')['aq']==0
 time.sleep(2.2);s=req();assert not s['online'] and s['ms']==-1 and s['gpuMs']==-1
 req('stop');assert app.wait(3)==0
 print('Benchmark, timeout and shutdown OK')
finally:
 if app.poll() is None:app.terminate();app.wait()
