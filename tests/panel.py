"""Settings through the web page, across restarts, old profiles, and with old and new apps."""
import subprocess,tempfile,time,http.client,json,struct,os
from playwright.sync_api import sync_playwright
d=tempfile.mkdtemp();ALL=(1<<14)-1;USUAL=ALL&~(1<<6)
def run():
    a=subprocess.Popen(['/tmp/controller036'],cwd=d,stdout=subprocess.PIPE,text=True)
    return a,int(a.stdout.readline().split()[-1])
def state(port,*keys):
    h=http.client.HTTPConnection('127.0.0.1',port,timeout=4)
    h.request('GET','/status',headers={'X-RKFG':'panel'})
    s=json.loads(h.getresponse().read());return tuple(s[k] for k in keys)
K=('prefEnabled','ovlCorner','ovlSize','ovlItems')
def write(v):
    p=[0,0,30,60,0,0,0,0,0,0,0,0,0,0,v];tag=0x524b0360;body=struct.pack('<15i',*p);c=tag
    for b in body:c=(c*31+b)&0xffffffff
    open(d+'/rkfg-state/profile.bin','wb').write(struct.pack('<I',tag)+body+struct.pack('<I',c))
a,port=run()
try:
    assert state(port,*K)==(0,1,0,USUAL),state(port,*K)
    with sync_playwright() as pw:
        b=pw.chromium.launch(args=['--no-sandbox']);p=b.new_page(viewport={'width':390,'height':844})
        errors=[];p.on('pageerror',lambda e:errors.append(str(e)))
        p.goto(f'http://127.0.0.1:{port}/');time.sleep(1.2)
        for s in ('#prefEnabled','#ovlCorner [data-val="3"]','#ovlSize [data-val="1"]','#ovlItems >> text=1% low','#ovlItems >> text=SSD temp'):
            p.click(s);time.sleep(1.2)
        want=(1,3,1,USUAL&~(1<<3)&~(1<<13));assert state(port,*K)==want and not errors,(state(port,*K),errors)
        p.click('#basic');time.sleep(1.2);assert state(port,'ovlItems')==(3,)
        p.click('#all');time.sleep(1.2);p.click('#ovlItems >> text=Fan');time.sleep(1.2)
        want=(1,3,1,ALL&~(1<<11));assert state(port,*K)==want
        b.close()
    a.terminate();a.wait();a,port=run();time.sleep(.4);assert state(port,*K)==want
    out=subprocess.check_output(['/tmp/rkfg-oldapp'],text=True).split();assert out==['reply','overlay=1'],out
    assert state(port,*K,'guard')==want+(42,)
    time.sleep(2.5)
    out=subprocess.check_output(['/tmp/rkfg-newapp'],text=True).split();assert out==['1','1','0','1'],out
    assert state(port,*K)==(0,)+want[1:],state(port,*K)
    # web pages on other sites must not reach the console through a rebound name
    def host(h):
        c=http.client.HTTPConnection('127.0.0.1',port,timeout=4);c.putrequest('GET','/status',skip_host=True)
        c.putheader('Host',h);c.putheader('X-RKFG','panel');c.endheaders();return c.getresponse().status
    assert [host('192.168.1.20:8765'),host('localhost:8765'),host('evil.example')]==[200,403,403]
    # a second copy takes over: the first one ends by itself and saves its settings
    b2,port2=run();a.wait(6);assert a.returncode==0;a,port=b2,port2;time.sleep(.4)
    assert port==8765 and state(port,*K)==(0,)+want[1:],(port,state(port,*K))
    a.send_signal(15);assert a.wait(4)==0;a,port=run()
    for old,new in ((1,(1,0,0,USUAL)),(11,(1,1,0,3)),(6,(0,3,0,USUAL)),(1|2|16|ALL<<8,(1,1,0,USUAL))): # 0.3.6, 0.3.7 FPS only, 0.3.7 off
        a.terminate();a.wait();write(old);a,port=run();time.sleep(.3);assert state(port,*K)==new,(old,state(port,*K))
finally:a.terminate()
print('panel OK')
