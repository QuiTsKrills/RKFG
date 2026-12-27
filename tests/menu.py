"""Tesztadatokkal ellenőrzi a menü és a lámpa közötti mérésváltást."""
import struct,socket,subprocess,tempfile,http.client,json
with tempfile.TemporaryDirectory() as d:
 p=subprocess.Popen(['/tmp/controller031'],cwd=d,stdout=subprocess.PIPE,text=True)
 try:
  port=int(p.stdout.readline().split()[-1])
  def req(path='status'):
   h=http.client.HTTPConnection('127.0.0.1',port,timeout=4)
   h.request('GET' if path=='status' else 'POST','/'+path,headers={'X-RKFG':'panel'})
   res=h.getresponse();data=res.read();h.close()
   assert res.status==200
   return json.loads(data)
  a=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);a.connect(('127.0.0.1',8775));a.settimeout(3)
  seq=0
  def frames(menu,count):
   global seq
   for i in range(count):
    seq+=1
    gen=int(not menu and i%2)
    a.send(struct.pack('<IId8f8i14i3I580x',0x524b0301,seq,seq/120,3,2 if gen else -1,10,1,1,1,0,0,1-gen,gen,540,0 if menu else 1,0,0,0,32 if menu else 0,1,1,60,120,540,1,0,0,0,0,0,0,0,0,0,1,0))
    reply=struct.unpack('<4I14i',a.recv(100))
   return reply
  req('base/60');req('engine/fsr');req('upscale/1')
  frames(True,130);s=req()
  assert s['menu'] and (s['out'],s['gen'],s['applied'])==(120,0,0),s
  req('test/start');assert frames(True,1)[3]&0x20000
  frames(False,130);s=req()
  assert not s['menu'] and (s['source'],s['gen'],s['applied'])==(60,60,1),s
  req('test/stop');req('base/30');req('engine/neural')
  frames(True,130);s=req()
  assert s['menu'] and s['out']==120 and s['gen']==0 and s['applied']==0 and s['base']==30 and s['upscale']==1,s
  print('Menu / benchmark / menu OK')
 finally:p.terminate();p.wait()
