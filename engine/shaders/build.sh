#!/usr/bin/env bash
# Rebuilds the picture guards in engine/data. Only needed after a change to guard.comp. Needs glslang, python3 and Mesa's
# Vulkan driver for AMD (RADV; 25.2.8 gives the files in this repository). guard.bin must come out as it is.
set -euo pipefail
cd "$(dirname "$0")"; t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
export RADV_PERFTEST=cswave32 RADV_FORCE_FAMILY=navi21 VK_ICD_FILENAMES=${VK_ICD_FILENAMES:-/usr/share/vulkan/icd.d/radeon_icd.json}
one(){ glslangValidator -V --target-env vulkan1.1 -DT_GEN="$2" "${@:3}" guard.comp -o "$t/$1.spv" >/dev/null
 RADV_DEBUG=shaders MESA_SHADER_CACHE_DISABLE=true python3 compile.py "$t/$1.spv" 0,2,2,2,2,2,2,7,7,3,7 8 "" > "$t/$1.txt" 2>&1
 SHADER_CACHE="$t/$1.cache" python3 compile.py "$t/$1.spv" 0,2,2,2,2,2,2,7,7,3,7 8 "" >/dev/null 2>&1
 python3 -I - "$t/$1" "../data/$1.bin" <<'PY'
import re,struct,sys
p,to=sys.argv[1:];out=b'';last=b'';high=[]
for l in open(p+'.txt').read().split('disasm:',1)[1].splitlines():
    m=re.search(r';\s*([0-9a-f]{8}(?:\s+[0-9a-f]{8})*)\s*$',l);r=re.search(r'\(then repeated (\d+) times\)',l)
    if m:
        if re.search(r's_movk_i32 s\d+, 0x8000\b',l):high.append(len(out)//4)
        last=b''.join(struct.pack('<I',int(w,16)) for w in m[1].split());out+=last
    elif r:out+=last*int(r[1])
    if 's_endpgm' in l:break
d=open(p+'.cache','rb').read();i=d.find(out[:32])-1320;r1,r2=struct.unpack_from('<2I',d,i+0xcc)
want={'guard':0x602c0007}.get(p.rsplit('/',1)[1],0x602c0009)
assert high==[12] and (r1,r2)==(want,0x988) and len(out)<=0x6000,(high,hex(r1),hex(r2),len(out)) # as in data/guard.h and network.h
open(to,'wb').write(out);print(to,len(out),'bytes')
PY
}
one guard 0.5
one guard-third 0.3333333 -DCAREFUL
one guard-thirds 0.6666667 -DCAREFUL
