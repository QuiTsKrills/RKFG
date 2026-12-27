"""A vezérlőindítás próbája PC-n. A konzolos értesítés szövege a stderr-re kerül."""
import http.client,json,socket,subprocess,time
from contextlib import contextmanager
def run():
    return subprocess.Popen(['/tmp/controller031'],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
@contextmanager
def active(expected):
    p=run()
    try:
        assert int(p.stdout.readline().strip().split()[-1])==expected
        def request(path='status'):
            h=http.client.HTTPConnection('127.0.0.1',expected,timeout=3)
            h.request('POST' if path=='stop' else 'GET','/'+path,headers={'X-RKFG':'panel'})
            res=h.getresponse();data=res.read();h.close()
            assert res.status==200
            return json.loads(data) if path else data.decode()
        assert '0.3.5' in request('')
        yield request
        request('stop')
        assert p.wait(3)==0 and "RKFG started" in p.stderr.read()
    finally:
        if p.poll() is None:p.terminate();p.wait()
with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as busy:
    busy.bind(('127.0.0.1',8775))
    with active(8765) as req:
        assert req()['bridge']==0
        busy.close();time.sleep(2.2);assert req()['bridge']==1
print('UDP busy, HTTP live, reconnect OK')
with active(8765) as req:assert req()['bridge']==1
print('Normal startup OK')
held=[]
try:
    for port in range(8765,8775):
        h=socket.socket();held.append(h);h.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1)
        h.bind(('127.0.0.1',port));h.listen()
        if port==8765:
            with active(8766) as req:assert req()['bridge']==1
    p=run();out,err=p.communicate(timeout=6)
    assert p.returncode==3 and 'RKFG web error' in err and 'started' not in err
    print('Fallback port and error notification OK')
finally:
    for h in held:h.close()
