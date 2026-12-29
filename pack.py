"""Csak a helyi fordításból származó fájlok kerülnek a beágyazott alkalmazásba."""
from pathlib import Path
import hashlib,json,re,zlib
base=max(d for d in Path('PS5-output').iterdir() if (d/'PPSA99317/eboot.bin').is_file())/'PPSA99317'
assert json.loads((base/'sce_sys/param.json').read_text())['localizedParameters']['en-US']['titleName']==(title:='RKFG Test 0.7.1')
files=sorted(p for p in base.rglob('*') if p.is_file())
h=hashlib.sha256()
with open('out/app.bin','wb') as b,open('out/table.inc','w') as t:
 for p in files:
  path=p.relative_to(base).as_posix()
  assert re.fullmatch(r'[a-zA-Z0-9._+/ -]+',path) and '..' not in path and len(path)<200 and not p.is_symlink()
  data=p.read_bytes()
  h.update(path.encode()+b'\0'+hashlib.sha256(data).digest())
  assert data,'empty file: '+path
  packed=zlib.compress(data,9)
  print('{'+json.dumps(path)+','+str(b.tell())+','+str(len(packed))+','+str(len(data))+'},',file=t)
  b.write(packed)
Path('out/version.inc').write_text('"0.7.1-'+h.hexdigest()[:10]+'"')
print(base,len(files),h.hexdigest()[:10])
Path('out/title.inc').write_text(json.dumps(title))
