"""Replaces an earlier RKFG Test, keeps it as a backup, and leaves other content alone."""
from pathlib import Path
import tempfile,subprocess,http.client,json,time,filecmp,shutil,sys
new=max(Path('PS5-output').iterdir())/'PPSA99317';old=Path(sys.argv[1])
def go(d):
    p=subprocess.Popen(['/tmp/embedded039'],cwd=d,stdout=subprocess.PIPE,text=True);port=int(p.stdout.readline().split()[-1])
    if port<8765 or port>8774:raise SystemExit(port)
    for i in range(400):
        c=http.client.HTTPConnection('127.0.0.1',port,timeout=4);c.request('GET','/status',headers={'X-RKFG':'panel'})
        s=json.loads(c.getresponse().read())
        if s['appState']!=2:break
        time.sleep(.03)
    p.terminate();p.wait();return s['appState']
def same(a,b):return all(filecmp.cmp(p,b/p.relative_to(a),shallow=False) for p in a.rglob('*') if p.is_file())
with tempfile.TemporaryDirectory() as d:
    h=Path(d)/'rkfg-state/homebrew/PPSA99317';h.parent.mkdir(parents=True);shutil.copytree(old,h)
    assert go(d)==1 and same(new,h) and same(old,next(Path(d).glob('rkfg-state/*/previous')))
    assert go(d)==1 and same(new,h)
with tempfile.TemporaryDirectory() as d:
    h=Path(d)/'rkfg-state/homebrew/PPSA99317';h.parent.mkdir(parents=True);shutil.copytree(old,h)
    m=h/'sce_sys/param.json';m.write_text(m.read_text().replace('RKFGFRAMEGEN0001','SOMETHINGELSE001'))
    assert go(d)==-2 and (h/'eboot.bin').stat().st_size==(old/'eboot.bin').stat().st_size
with tempfile.TemporaryDirectory() as d:assert go(d)==1
# power loss in the middle of the copy, then a second start
with tempfile.TemporaryDirectory() as d:
    h=Path(d)/'rkfg-state/homebrew/PPSA99317';h.parent.mkdir(parents=True);shutil.copytree(old,h)
    p=subprocess.Popen(['/tmp/embedded039'],cwd=d,stdout=subprocess.PIPE,text=True);p.stdout.readline();time.sleep(.08);p.kill();p.wait()
    assert same(old,h) # the installed app is untouched until the new one is complete
    assert go(d)==1 and same(new,h)
    # going back to the old version and forward again keeps both backups
    shutil.rmtree(h);shutil.copytree(old,h);assert go(d)==1 and same(new,h)
    assert len(list(Path(d).glob('rkfg-state/*/previous*')))==2
print('upgrade OK')
