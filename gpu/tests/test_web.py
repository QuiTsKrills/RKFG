"""A visszacsatolási címre korlátozott, GPU nélküli webteszt."""
import http.client,json,subprocess,sys
p=subprocess.Popen([sys.argv[1]],stdout=subprocess.PIPE,text=True)
try:
    port=int(p.stdout.readline().strip().rstrip('/').split(':')[-1])
    def req(path,code=200,headers=None,method='POST'):
        c=http.client.HTTPConnection('127.0.0.1',port,timeout=4)
        c.request(method,path,headers={'X-RKFG':'panel'} if headers is None else headers)
        res=c.getresponse()
        text=res.read().decode()
        c.close()
        assert res.status==code,(path,res.status)
        if path=='/':
            assert 'ADAPTIVE' in text and 'PIN' not in text and 'password' not in text
        else:return json.loads(text)
    req('/',headers={},method='GET')
    req('/base/20',404)
    req('/target/100',404);req('/target/80',404)
    req('/mode/fixed',403,{})
    req('/mode/fixed',403,{'X-RKFG':'panel','Sec-Fetch-Site':'cross-site'})
    req('/mode/adaptive')
    for b in (30,40,60):
        assert req('/base/'+str(b))['base']==b
        for t in (60,90,120):assert req('/target/'+str(t))['rate']==t
    assert req('/mode/fixed')['rate']==120
    assert req('/mode/off')['rate']==60
    for q in (540,720,900,1080,1440,0):assert req('/quality/'+str(q))['quality']==q
    req('/engine/blend',404)
    assert req('/engine/fsr')['rate']==120
    req('/mode/adaptive',404)
    for k in ('mini','dynamic','low'):
        assert req('/'+k+'/1')[k]==1
        req('/'+k+'/2',404)
    assert req('/upscale/2')['upscale']==2
    assert req('/engine/off')['upscale']==2
    req('/upscale/4',404)
    req('/profile/4',404); n=req('/status',method='GET')
    assert 'profile' not in n
    assert n['cpu']==n['gpuBudget']==n['ram']==n['cpuMs']==n['paceMs']==-1 and n['cpuSource']==0
    for e in ('fsr','off','neural'):assert req('/engine/'+e)['engine']==e
    for k,v in [('cut',1),('guard',70),('sharp',0)]:
        assert req(f'/{k}/{v}')[k]==v
    for bad in ['sharp/101','guard/-1','cut/2','profile/8','speed/2000','path/4','split/1','split/0']:
        req('/'+bad,404)
    assert req('/test/start')['bench']==1
    req('/quality/540',409)
    assert req('/test/stop')['bench']==0
    req('/profile/0',404)
    print('HTTP OK')
finally:
    p.terminate();p.wait()
