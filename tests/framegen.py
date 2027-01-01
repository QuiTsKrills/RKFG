"""RKFG's side of frame generation in games, with a stand-in for the payload loader and the engine. Build: see docs/TESTING.md"""
import http.client,json,os,socket,subprocess,tempfile,threading,time
d=tempfile.mkdtemp();F=d+'/rkfg-state/fg/';got=[]
os.makedirs(F+'logs');open(F+'config.txt','w').close();open(F+'logs/x','w').close()
srv=socket.socket();srv.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1);srv.bind(('127.0.0.1',19021))
def loader():
    while True:
        c,_=srv.accept();b=b''
        while x:=c.recv(4096):b+=x
        got.append(b)
def run():
    a=subprocess.Popen(['/tmp/controllerfg'],cwd=d,stdout=subprocess.PIPE,stderr=open(d+'/notes','a'),text=True);return a,int(a.stdout.readline().split()[-1])
def ask(path='/status',m='GET'):
    h=http.client.HTTPConnection('127.0.0.1',port,timeout=4);h.request(m,path,headers={'X-RKFG':'panel'});return json.loads(h.getresponse().read())
def switch():
    try:return open(F+'switch').read()
    except OSError:return ''
def engine(phase,real=0,added=0,user=1,why='',pid=None,floor=30):
    open(F+'t','w').write(f'{pid or os.getpid()} {int(time.time())} {phase} {real} {added} {user} {floor} {why}\n');os.rename(F+'t',F+'state')
def expect(text,state,limit=6):
    t=time.time()
    while True:
        s=ask()
        if text in s['fgText'] and s['fgState']==state:break
        assert time.time()-t<limit,(text,s['fgText'],s['fgState']);time.sleep(.1)
    print('ok  ',s['fgText'] or 'off');return s
def said(line,limit=3):
    t=time.time()
    while switch()!=line+' test\n':assert time.time()-t<limit,(line,switch());time.sleep(.05)
a,port=run()
try:
    s=ask();assert (s['engine'],s['fgText'],s['fgState'])==('off','',0) and not got and os.listdir(F) in(['switch'],[]),os.listdir(F)
    ask('/engine/neural','POST');expect('loader not running',-1);said('1 0 3 2 0 0 0 50 0')
    ask('/engine/off','POST');expect('',0);said('0 0 3 2 0 0 0 50 0');srv.listen(2);threading.Thread(target=loader,daemon=True).start()
    ask('/engine/neural','POST');expect('Starting',1);time.sleep(.5);assert got==[b'engine'],got
    engine(1);expect('Ready',1)
    ask('/blur/2','POST');said('1 0 3 2 0 0 0 50 2');ask('/blur/0','POST');ask('/quality/720','POST');said('1 33 3 2 0 0 0 50 0');ask('/quality/1080','POST');said('1 50 3 2 0 0 0 50 0');ask('/guard/60','POST');said('1 50 3 2 0 0 0 60 0');ask('/guard/50','POST');ask('/quality/0','POST');ask('/low/1','POST');ask('/upscale/3','POST');said('1 0 2 2 0 0 0 50 0');ask('/upscale/0','POST')
    engine(2);expect('Loading',1);engine(3);expect('Loading',1);engine(3,why='The game renders "high"');expect('The game renders  high',-1)
    engine(4,300,299);s=expect('On',2);assert (s['fgReal'],s['fgGen'])==(30,30)
    ask('/quality/1080','POST');expect('restart the game',2);ask('/quality/0','POST');time.sleep(.6);assert ask()['fgText']=='On'
    ask('/target/120','POST');said('1 0 2 4 0 0 0 50 0');ask('/target/90','POST');said('1 0 2 3 0 0 0 50 0');ask('/mode/adaptive','POST');said('1 0 2 3 90 0 0 50 0');ask('/target/120','POST');said('1 0 2 4 120 0 0 50 0');expect('On',2);ask('/target/60','POST');said('1 0 2 2 60 0 0 50 0');ask('/mode/fixed','POST');said('1 0 2 2 0 0 0 50 0');expect('On',2)
    engine(5);expect('Paused',1);engine(6,user=0);expect('Off in game',1);engine(4,300,300);expect('On',2)
    ask('/engine/fsr','POST');said('1 0 2 2 0 1 0 50 0');expect('On',2);ask('/engine/neural','POST');said('1 0 2 2 0 0 0 50 0');expect('On',2)
    assert ask('/status')['ownLsfg']==0;os.makedirs(d+'/rkfg-state/lsfg',exist_ok=True);L=d+'/rkfg-state/lsfg/lsfg4.bin';open(L,'w').close();time.sleep(1.2);assert ask('/status')['ownLsfg']==1
    ask('/engine/lsfg','POST');said('1 0 2 2 0 2 0 50 0');expect('On',2);assert ask('/status')['engine']=='lsfg';os.unlink(L);expect('LSFG file missing',-1);open(L,'w').close();expect('On',2)
    ask('/engine/fsr','POST');said('1 0 2 2 0 1 0 50 0');ask('/engine/neural','POST');said('1 0 2 2 0 0 0 50 0');expect('On',2)
    engine(10,why='Restart the game for 120 Hz');expect('for 120 Hz',1);engine(10);expect('turn on Force 120 Hz',1);ask('/force120/1','POST');expect('stays at 60 Hz',1);said('1 0 2 2 0 0 1 50 0');ask('/force120/0','POST');engine(4,300,300);expect('On',2);
    engine(9);time.sleep(4);assert got==[b'engine']*2,got # the next one is on its way
    engine(1);expect('Ready',1);engine(4,300,300);expect('On',2);engine(9);expect('crashed twice',-1);said('0 0 2 2 0 0 0 50 0');n=len(got)
    ask('/engine/off','POST');expect('',0);ask('/engine/neural','POST');expect('Starting',1);time.sleep(3);assert len(got)==n+1
    engine(8);expect('Restart the game',1);engine(7,why='Only game version 01.002.001 is supported');expect('Only game version',-1)
    engine(1);open(d+'/rkfg-state/disable','w').close();expect('Disabled',-1);said('0 0 2 2 0 0 0 50 0');os.remove(d+'/rkfg-state/disable');expect('Ready',1)
    engine(4,300,300,pid=4000000);expect('Starting',1) # its process is gone
    engine(1);time.sleep(1);n=len(got);a.terminate();a.wait(6);said('0 0 2 2 0 0 0 50 0')
    a,port=run();expect('Ready',1);said('1 0 2 2 0 0 0 50 0');assert len(got)==n # the setting is kept, a waiting engine is not doubled
    # switched off, the display still counts 60: every frame is shown twice
    os.makedirs(d+'/rkfg-state/prefbar')
    def shows(want):
        t=time.time()
        while True:
            open(d+'/rkfg-state/prefbar/status.kv','w').write(f'ts={int(time.time())}\nidle=0\nfps=60\n');f=ask()['displayFps']
            if f==want:break
            assert time.time()-t<5,(want,f);time.sleep(.1)
    engine(4,300,300);shows(60);ask('/engine/off','POST');engine(6,299,0);shows(30);ask('/engine/neural','POST');engine(4,300,300);shows(60);engine(1);os.remove(d+'/rkfg-state/prefbar/status.kv');print('ok   real FPS while off')
    # notices: the start, then each game once
    os.makedirs(d+'/rkfg-state/titles');time.sleep(4);t=d+'/rkfg-state/titles/'
    os.mkdir(t+'PPSA38500_000');time.sleep(3);os.mkdir(t+'PPSA00001_000');time.sleep(2);os.rmdir(t+'PPSA00001_000');time.sleep(2);os.rmdir(t+'PPSA38500_000');time.sleep(6);os.mkdir(t+'PPSA38500_000');time.sleep(3)
    notes=open(d+'/notes').read().split('\n');assert notes==[f'RKFG started - Web {port}']*2+['Game started PPSA38500']*2+[''],notes;print('ok   notices')
finally:a.kill()
print('framegen OK')
