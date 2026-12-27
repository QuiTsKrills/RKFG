from playwright.sync_api import sync_playwright
import subprocess,pathlib
app=subprocess.Popen(['/tmp/probe021'],stdout=subprocess.PIPE,text=True)
try:
 port=int(app.stdout.readline())
 with sync_playwright() as pw:
  b=pw.chromium.launch(executable_path='/tmp/chromium',args=['--no-sandbox'])
  p=b.new_page(viewport={'width':390,'height':844})
  errors=[]
  p.on('pageerror',lambda e: errors.append(str(e)))
  p.goto(f'http://127.0.0.1:{port}/')
  p.wait_for_selector('#preview',timeout=4500)
  p.wait_for_timeout(800)
  p.screenshot(path='/tmp/gpu-ui.png')
  data=bytes(p.locator('#preview').evaluate("c=>Array.from(c.getContext('2d').getImageData(0,0,192,108).data).filter((v,i)=>i%4!==3)"))
  assert data in [pathlib.Path(f'/tmp/frame{i}.rgb').read_bytes() for i in range(2)]
  assert not errors,errors
  print('Preview RGB OK',p.evaluate('document.documentElement.scrollWidth'))
  b.close()
finally:
 app.terminate();app.wait()
