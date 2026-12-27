"""Simulate local title hints and frame confirmations. No PS5 required."""
from pathlib import Path
from playwright.sync_api import sync_playwright,expect
import tempfile,subprocess,http.client,json,time,struct,socket
with tempfile.TemporaryDirectory() as d:
 state=Path(d)/'rkfg-state';titles=state/'titles';titles.mkdir(parents=True)
 (titles/'PPSA12345_000').mkdir()
 (titles/'PPSA1234X_000').mkdir()
 # Pre-0.3.3 settings, with the old split flag and guard value.
 raw=struct.pack('<I14i',0x524b0300,1,0,40,80,720,0,0,25,74,0,1,1,0,1)
 v=0x524b0300
 for n in raw[4:]:v=(v*31+n)&0xffffffff
 (state/'profile.bin').write_bytes(raw+struct.pack('<I',v))
 app=subprocess.Popen(['/tmp/controller031'],cwd=d,stdout=subprocess.PIPE,text=True)
 try:
  port=int(app.stdout.readline().split()[-1])
  def req(path='status',code=200):
   h=http.client.HTTPConnection('127.0.0.1',port,timeout=4)
   h.request('GET' if path=='status' else 'POST','/'+path,headers={'X-RKFG':'panel'})
   res=h.getresponse();data=res.read();h.close()
   assert res.status==code
   return json.loads(data)
  s=req();assert s['appTitle']=='PPSA12345' and s['detection']==1 and not s['online'] and not s['overlayFrame']
  assert s['target']==90 and s['guard']==74 and s['quality']==720 and s['base']==40 and s['cut']==1 and 'split' not in s and 'profile' not in s
  assert struct.unpack('<I14iI',(state/'profile.bin').read_bytes())[4]==90
  req('target/80',404);req('mode/adaptive');assert req('target/90')['rate']==90
  assert req('mode/fixed')['rate']==80
  req('split/1',404);req('profile/4',404)
  (titles/'CUSA98765_001').mkdir()
  time.sleep(1.15);assert req()['detection']==3 and not req()['appTitle']
  a=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);a.connect(('127.0.0.1',8775));a.settimeout(2)
  def send(seq,flag):
   a.send(struct.pack('<IId8f8i14i3I580x12sI',0x524b0301,seq,seq/120,3,-1,10,1,1,1,0,0,1,0,540,0,0,0,0,32,1,0,40,90,720,0,0,25,74,0,1,0,0,1,0,1,0,b'PPSA99317',flag))
   return struct.unpack('<4I14i',a.recv(100))
  with sync_playwright() as pw:
   browser=pw.chromium.launch(executable_path='/tmp/chromium',args=['--no-sandbox'])
   page=browser.new_page(viewport={'width':375,'height':810})
   page.goto(f'http://127.0.0.1:{port}/#monitor')
   assert send(1,1)[-3]==0
   s=req();assert s['overlayCapable'] and not s['overlayFrame'] and s['detection']==2
   send(2,2)
   expect(page.locator('#overlayState')).to_have_text('Overlay active',timeout=1700)
   assert page.locator('#monitorApp').inner_text()=='RKFG Test'
   assert page.evaluate('document.documentElement.scrollWidth<=innerWidth')
   assert 'Split screen' not in page.content() and not page.locator('#profile').count()
   page.screenshot(path='/tmp/monitor33.png')
   expect(page.locator('#overlayState')).to_have_text('Waiting for client',timeout=5000)
   s=req();assert not s['online'] and not s['overlayFrame'] and s['out']==0
   browser.close()
  print('Title hints, ambiguity, split migration, overlay confirmation, disconnect OK')
 finally:app.terminate();app.wait()
