"""SPIR-V to the PS5's GPU code with Mesa's Vulkan driver for AMD. SPDX-License-Identifier: GPL-3.0-or-later"""
import os,re,struct,subprocess
here=os.path.dirname(os.path.abspath(__file__))
env=dict(os.environ,RADV_PERFTEST='cswave32',RADV_FORCE_FAMILY='navi21',VK_ICD_FILENAMES=os.environ.get('RADV_ICD','/usr/share/vulkan/icd.d/radeon_icd.json'))
def program(spv):
    """code, rsrc1, rsrc2, group size, what each binding is, the words that take the memory's address"""
    dis=subprocess.run(['spirv-dis',spv],check=True,capture_output=True,text=True).stdout
    var=dict(re.findall(r'(%\w+) = OpVariable (%\w+)',dis));ptr={a:(b,c) for a,b,c in re.findall(r'(%\w+) = OpTypePointer (\w+) (%\w+)',dis)};typ=dict(re.findall(r'(%\w+) = (OpType\w+)',dis));k={}
    for v,i in re.findall(r'OpDecorate (%\w+) Binding (\d+)',dis):
        where,to=ptr[var[v]];k[int(i)]={'OpTypeSampledImage':'S','OpTypeImage':'I'}.get(typ[to]) or('U' if where=='Uniform' and re.search(r'OpDecorate %s Block'%re.escape(to),dis) else 'B')
    kind=''.join(k.get(i,'B') for i in range(max(k)+1)) # a binding the shader does not use is a buffer
    cache=spv+'.cache';arg=['python3',here+'/compile.py',spv,','.join(str({'S':1,'I':3,'U':6,'B':7}[c]) for c in kind),'0']
    r=subprocess.run(arg,env=dict(env,RADV_DEBUG='shaders',MESA_SHADER_CACHE_DISABLE='true'),capture_output=True,text=True)
    subprocess.run(arg,env=dict(env,SHADER_CACHE=cache),capture_output=True,check=True)
    out=last=b'';high=[]
    for l in (r.stdout+r.stderr).split('disasm:',1)[1].splitlines():
        m=re.search(r';\s*([0-9a-f]{8}(?:\s+[0-9a-f]{8})*)\s*$',l);q=re.search(r'\(then repeated (\d+) times\)',l)
        if m:
            if re.search(r's_movk_i32 \S+, 0x8000\b',l):high.append(len(out)//4)
            last=b''.join(struct.pack('<I',int(w,16)) for w in m[1].split());out+=last
        elif q:out+=last*int(q[1])
        if 's_endpgm' in l:break
    d=open(cache,'rb').read();at=d.find(out[:32]);assert at>1116,spv;r1,r2=struct.unpack_from('<2I',d,at-1320+0xcc)
    assert not r2&1 and (r2>>1&31)==3,(spv,hex(r2)) # no spill memory; the table is the only argument
    assert all(struct.unpack_from('<I',out,i*4)[0]&0xffff==0x8000 for i in high)
    return out,r1,r2,tuple(map(int,re.search(r'LocalSize (\d+) (\d+) (\d+)',dis).groups())),kind,high
