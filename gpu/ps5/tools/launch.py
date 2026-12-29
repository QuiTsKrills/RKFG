import base64,sys
from pathlib import Path
from playwright.sync_api import sync_playwright
bg=base64.b64encode(Path('waves_5.png').read_bytes()).decode()
h='''<style>*{margin:0}body{width:3840px;height:2160px;background:url(data:image/png;base64,%s);position:relative;font-family:Inter,system-ui,sans-serif}
.v{position:absolute;inset:0;background:radial-gradient(ellipse 1500px 620px at 50%% 47%%,rgba(6,14,23,.80),rgba(6,14,23,.45) 55%%,transparent 100%%)}
.c{position:absolute;left:0;right:0;top:812px;text-align:center}
h1{font-size:360px;font-weight:700;letter-spacing:-14px;line-height:1;color:#f5f7fc}h1 span{color:#8bf9c4}
p{font-size:66px;letter-spacing:9px;color:#b4bdcc;margin-top:34px}</style><div class=v></div><div class=c><h1>RK<span>FG</span></h1><p>Frame generation for PS5</p></div>'''%bg
with sync_playwright() as pw:
    b=pw.chromium.launch(args=['--no-sandbox']);p=b.new_page(viewport={'width':3840,'height':2160});p.set_content(h);p.wait_for_timeout(800);p.screenshot(path='launch.png');b.close()
