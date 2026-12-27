"""Simulate PrefBar telemetry and its configuration API, without a console."""
import tempfile,time,subprocess,threading
from pathlib import Path
from http.server import BaseHTTPRequestHandler,HTTPServer
from playwright.sync_api import sync_playwright,expect
class Receiver(BaseHTTPRequestHandler):
 protocol_version='HTTP/1.1'
 def do_PUT(self):
  assert self.path=='/api/v1/config' and self.headers['Content-Type']=='text/plain'
  writes.append(self.rfile.read(int(self.headers['Content-Length'])).decode())
  config.write_text(writes[-1])
  body=b'{"saved":true,"apply":"next_game_session"}'
  self.send_response(200);self.send_header('Content-Length',str(len(body)));self.end_headers()
  self.wfile.write(body)
with tempfile.TemporaryDirectory() as d,HTTPServer(('127.0.0.1',8998),Receiver) as server:
 root=Path(d)/'rkfg-state/prefbar';root.mkdir(parents=True)
 config=root/'prefbar.conf';status=root/'status.kv';writes=[]
 original='[overlay]\noverlay=0\nshow_fps=0\noverlay_horizontal=1\noverlay_corner=3\nshow_cpu_temp=1\nfan_target_temperature=system\ntext_opacity=95\n'
 config.write_text(original)
 def report(value='59.9',age=0,idle=0):
  status.write_text(f'ts={int(time.time())-age}\nidle={idle}\nfps={value}\n')
 report()
 threading.Thread(target=server.serve_forever,daemon=True).start()
 app=subprocess.Popen(['/tmp/controller031'],cwd=d,stdout=subprocess.PIPE,text=True)
 try:
  port=int(app.stdout.readline().split()[-1])
  # Request before PrefBar exists and restart before the config becomes available.
  import http.client,json
  def api(path='status'):
   h=http.client.HTTPConnection('127.0.0.1',port,timeout=4)
   h.request('GET' if path=='status' else 'POST','/'+path,headers={'X-RKFG':'panel'})
   r=h.getresponse();data=json.loads(r.read());h.close();return data
  config.unlink();status.unlink()
  api('prefEnabled/1');time.sleep(.35)
  assert api()['prefPending']==1 and not writes
  app.terminate();app.wait()
  config.write_text(original)
  app=subprocess.Popen(['/tmp/controller031'],cwd=d,stdout=subprocess.PIPE,text=True)
  port=int(app.stdout.readline().split()[-1])
  time.sleep(1.3)
  assert api()['prefPending']==-1 and len(writes)==1 and not (root.parent/'game-overlay.pending').exists()
  report()
  with sync_playwright() as pw:
   b=pw.chromium.launch(executable_path='/tmp/chromium',args=['--no-sandbox'])
   p=b.new_page(viewport={'width':360,'height':800})
   p.goto(f'http://127.0.0.1:{port}/#monitor')
   report()
   expect(p.locator('#monitorFPS')).to_have_text('59.9 FPS')
   assert len(writes)==1
   for v in [0,1]:
    report()
    p.locator(f'#prefEnabled button[data-val="{v}"]').click(timeout=4000)
    expect(p.locator('#prefInfo')).to_contain_text('Saved')
    expect(p.locator(f'#prefEnabled button[data-val="{v}"]')).to_have_attribute('aria-pressed','true')
    assert writes[-1]==original.replace('overlay=0',f'overlay={v}').replace('show_fps=0','show_fps=1').replace('overlay_horizontal=1','overlay_horizontal=0').replace('overlay_corner=3','overlay_corner=1').replace('show_cpu_temp=1','show_cpu_temp=0')
   assert p.evaluate('document.documentElement.scrollWidth<=innerWidth')
   report(age=10)
   expect(p.locator('#monitorFPS')).to_have_text('–')
   expect(p.locator('#prefInfo')).to_contain_text('requires PrefBar')
   report('120',idle=1)
   expect(p.locator('#prefEnabled')).to_be_visible()
   expect(p.locator('#monitorFPS')).to_have_text('–')
   report('30.0')
   expect(p.locator('#monitorFPS')).to_have_text('30.0 FPS')
   b.close()
 finally:
  app.terminate();app.wait();server.shutdown()
print('PrefBar sample, settings, idle and stale data OK')
