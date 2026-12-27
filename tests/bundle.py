from pathlib import Path
import tempfile,subprocess,http.client,json,time,filecmp
root=max(Path('PS5-output').iterdir())/'PPSA99317'
with tempfile.TemporaryDirectory() as d:
 for k in range(4):
  proc=subprocess.Popen(['/tmp/embedded035'],cwd=d,stdout=subprocess.PIPE,text=True)
  try:
   port=int(proc.stdout.readline().split()[-1])
   def request(path='status'):
    c=http.client.HTTPConnection('127.0.0.1',port,timeout=4)
    c.request('GET' if path=='status' else 'POST','/'+path,headers={'X-RKFG':'panel'})
    res=json.loads(c.getresponse().read());c.close();return res
   for i in range(180):
    s=request()
    if s['appState']!=2:break
    time.sleep(.045)
   assert s['appState']==(-2 if k>=2 else 1),s['appState']
   folder=next(Path(d).glob('rkfg-state/homebrew/PPSA99317'))
   if k<2:
    for p in root.rglob('*'):
     if p.is_file():assert filecmp.cmp(p,folder/p.relative_to(root),shallow=False)
   if k==2:assert (folder/'eboot.bin').read_bytes()==b'test'
   if k==1:(folder/'eboot.bin').write_bytes(b'test')
   request('stop');assert proc.wait(4)==0
   print(['Embedded files match','Repeat launch OK','Damaged package detected','Original preserved'][k])
  finally:
   if proc.poll() is None:proc.terminate();proc.wait()
