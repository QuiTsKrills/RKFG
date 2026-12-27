# PC-only integration test with two consecutive raw 1920x1080 RGBA frames.
import subprocess,http.client,time,json,sys
app=subprocess.Popen(['/tmp/controller031'],stdout=subprocess.PIPE,text=True)
try:
 port=int(app.stdout.readline().strip().split()[-1])
 def status():
  h=http.client.HTTPConnection('127.0.0.1',port,timeout=3);h.request('GET','/status',headers={'X-RKFG':'panel'})
  s=json.loads(h.getresponse().read());h.close();return s
 assert not status()['online']
 with open(sys.argv[1],'rb') as f,open(sys.argv[2],'wb') as out:
  proc=subprocess.Popen(['/tmp/cap202'],stdin=f,stdout=out)
  start=time.monotonic();found=False
  while time.monotonic()-start<100:
   s=status()
   if s['imageSamples']==2:
    print('image samples',s['imageSamples'],'difference',s['change'],flush=True)
    found=s['online'] and s['change']>=0;break
   if proc.poll() is not None and proc.returncode:break
   time.sleep(.04)
  assert proc.wait(100)==0 and found
 a=open(sys.argv[1],'rb').read();b=open(sys.argv[2],'rb').read()
 n=1920*1080*4
 assert len(a)==2*n and len(b)==n and b!=a[:n] and b!=a[n:] and max(b[0::4])>1
 print('Midpoint OK',len(b))
finally:app.terminate();app.wait()
