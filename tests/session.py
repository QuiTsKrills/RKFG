import subprocess,tempfile,http.client,time,json,pathlib
with tempfile.TemporaryDirectory() as d:
 def run():
  global process,port
  process=subprocess.Popen(['/tmp/controller031'],cwd=d,stdout=subprocess.PIPE,text=True)
  port=int(process.stdout.readline().split()[-1])
 def req(path='status'):
  h=http.client.HTTPConnection('127.0.0.1',port,timeout=4)
  h.request('GET' if path=='status' else 'POST','/'+path,headers={'X-RKFG':'panel'})
  res=h.getresponse();data=res.read();h.close()
  assert res.status==200,(path,res.status)
  return json.loads(data)
 def stop():
  req('stop');assert process.wait(3)==0
 run()
 try:
  assert req()['online']==0
  req('engine/neural');req('low/1');req('sharp/12');stop();run()
  a=req();assert a['low']==1 and a['sharp']==12 and a['saved']==1
  game=subprocess.Popen(['/tmp/game031',str(port)])
  time.sleep(1.25)
  a=req();print({k:a[k] for k in ('gameKind','online','source','gen','out','guard','saved')})
  assert (a['gameKind'],a['source'],a['gen'],a['out'],a['guard'])[1:]==(30,30,60,74)
  req('sharp/38')
  assert game.wait(4)==0
  time.sleep(2.2);a=req();assert not a['online'] and a['out']==0
  stop();run();a=req();assert a['sharp']==38 and a['guard']==74
  stop()
  (pathlib.Path(d)/'rkfg-state/profile.bin').write_bytes(b'invalid')
  run();a=req();assert a['saved']==-1 and a['engine']=='off'
  stop();print('Save, reload, sync, disconnect and corrupt profile OK')
 finally:
  if process.poll() is None:process.terminate();process.wait()
