"""Az új cím a 99176 mappa módosítása nélkül települ."""
from pathlib import Path
import tempfile,subprocess,http.client,json,time,filecmp
from playwright.sync_api import sync_playwright
root=max(Path('PS5-output').iterdir())/'PPSA99317'
with tempfile.TemporaryDirectory() as d:
 state=Path(d)/'rkfg-state'
 old=state/'homebrew/PPSA99176';old.mkdir(parents=True)
 (old/'eboot.bin').write_bytes(b'old')
 prev=state/'homebrew/PPSA99317';(prev/'sce_sys').mkdir(parents=True)
 (prev/'sce_sys/param.json').write_bytes(Path('tests/previous.json').read_bytes())
 with (prev/'eboot.bin').open('wb') as f:f.truncate(27279117)
 sm=state/'shadowmount';sm.mkdir()
 listing=sm/'manual.lst';listing.write_text('# example\n/data/other')
 for k in range(3):
  proc=subprocess.Popen(['/tmp/embedded035'],cwd=d,stdout=subprocess.PIPE,text=True)
  try:
   port=int(proc.stdout.readline().split()[-1])
   def request(path='status'):
    c=http.client.HTTPConnection('127.0.0.1',port,timeout=4)
    c.request('GET' if path=='status' else 'POST','/'+path,headers={'X-RKFG':'panel'})
    res=json.loads(c.getresponse().read());c.close();return res
   for i in range(220):
    s=request()
    if s['appState']!=2:break
    time.sleep(.04)
   assert s['appState']==(-2 if k==2 else 1),s
   assert s['registration']==[1,2,0][k],s
   assert listing.read_text()=='# example\n/data/other\n/data/homebrew/PPSA99317\n'
   assert (old/'eboot.bin').read_bytes()==b'old'
   folder=state/'homebrew/PPSA99317'
   if k<2:
    for p in root.rglob('*'):
     if p.is_file():assert filecmp.cmp(p,folder/p.relative_to(root),shallow=False)
   assert next(state.glob('*/previous/eboot.bin')).stat().st_size==27279117
   if k==0:
    with sync_playwright() as pw:
     b=pw.chromium.launch(executable_path='/tmp/chromium',args=['--no-sandbox'])
     page=b.new_page(viewport={'width':390,'height':844})
     page.goto(f'http://127.0.0.1:{port}/')
     page.wait_for_selector('#installer',timeout=3400)
     print(page.locator('#installInfo').inner_text())
     assert 'Added' in page.locator('#installInfo').inner_text()
     assert page.locator('#library').get_attribute('href')=='http://127.0.0.1:10101/'
     b.close()
   if k==1:(folder/'eboot.bin').write_bytes(b'new conflict')
   if k==2:assert (folder/'eboot.bin').read_bytes()==b'new conflict'
   request('stop');assert proc.wait(4)==0
   print(['Prior title untouched. New title installed','Repeat launch OK','Conflict preserved'][k])
  finally:
   if proc.poll() is None:proc.terminate();proc.wait()
