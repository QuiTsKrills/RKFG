"""Makes lsfg4.bin, which RKFG's LSFG 4 needs, from your own copy of Lossless Scaling. RKFG contains nothing of it: do not
share Lossless.dll or the file this makes. Works on Linux and in WSL. SPDX-License-Identifier: GPL-3.0-or-later
    python3 tools/lsfg/make.py <Lossless.dll> [lsfg4.bin] [light]
Needs: apt install nodejs glslang-tools spirv-tools mesa-vulkan-drivers libvulkan1"""
import hashlib,json,os,re,struct,subprocess,sys,tempfile
here=os.path.dirname(os.path.abspath(__file__));sys.path.insert(0,here+'/../../engine/shaders')
from programs import program
if len(sys.argv)<2:sys.exit(__doc__)
data=json.load(open(here+'/graph.json'));dll=open(sys.argv[1],'rb').read();light=len(sys.argv)>3 # less work for the GPU
if hashlib.sha256(dll).hexdigest()!=data['dll']:sys.exit('This is not the Lossless.dll of version 3.3.0.0. Update Lossless Scaling on Steam; a newer one is not known yet.')
def resources(d): # RCDATA of a PE file
    u16=lambda a:struct.unpack_from('<H',d,a)[0];u32=lambda a:struct.unpack_from('<I',d,a)[0];pe=u32(60);opt=pe+24;first=opt+u16(pe+20)
    parts=[struct.unpack_from('<4I',d,first+40*i+8) for i in range(u16(pe+6))];place=lambda v:next(v-a+r for s,a,rs,r in parts if a<=v<a+max(s,rs))
    root=place(u32(opt+112+16));entries=lambda a:[(u32(a+16+8*i),u32(a+20+8*i)) for i in range(u16(a+12)+u16(a+14))]
    for t,a in entries(root):
        if t==10:
            for n,b in entries(root+(a&0x7fffffff)):
                e=root+entries(root+(b&0x7fffffff))[0][1];yield n,d[place(u32(e)):place(u32(e))+u32(e+4)]
t=tempfile.mkdtemp();n=0
for i,b in resources(dll):
    if str(i) in data['resources']:
        assert hashlib.sha256(b).hexdigest()==data['resources'][str(i)];open(f'{t}/{i}.dxbc','wb').write(b);n+=1
assert n==len(data['resources'])
subprocess.run(['node',here+'/glsl.js',t],check=True)
# Two things that let Mesa keep all sums until the end of a shader, which runs out of registers: a condition around each store
# (the GPU itself drops one outside an image), and the network's constant terms, which it would add first. `precise` keeps their place.
for i in {s[0] for s in data['shaders']}:
    f=f'{t}/{i}.comp';s=open(f).read();s,n=re.subn(r'if \(all\(lessThan\(uvec2\(p\), uvec2\(imageSize\((\w+)\)\)\)\)\) imageStore\(',r'imageStore(',s);assert n
    s=re.sub(r'((r\d+)(\.\w+)? = (?:vec\d|float)?\(?-?[\d.][^;r]*; //[^\n]*\n\s*r\d+(\.\w+)? = )([^;\n]*) \+ ([^;\n]*);( // add)',lambda m:f'{m[1]}bias({m[5]}, {m[6]});{m[7]}' if m[2] in re.findall(r'r\d+',m[5]+' '+m[6]) else m[0],s)
    s=s.replace('void main()',''.join(f'{v} bias({v} a, {v} b) {{ precise {v} c = a + b; return c; }}\n' for v in('float','vec2','vec3','vec4'))+'void main()',1);open(f,'w').write(s)
FORMAT={'r8':(1,1),'r16f':(13,2),'rg16f':(29,4),'rgba8':(56,4),'rgba16f':(71,8)};GAME={'newer':0xfffe,'older':0xffff,'added':0xfffd,'scratch':0xfffd} # what nobody reads goes where the added frame will be
# the programs, for the PS5's GPU and for the Vulkan driver of RKFG Test
order=[l.split()[1] for l in data['graphs']['3840x2160']['33'] if l.startswith('shader')]
code=spirv=b'';high=[];programs=vulkan=b'';kinds={}
for n in order:
    s=f'{t}/{n[1:]}';subprocess.run(['glslangValidator','-V','--target-env','vulkan1.1',s+'.comp','-o',s+'.spv'],check=True,stdout=subprocess.DEVNULL)
    subprocess.run(['spirv-opt','-Os','--strip-debug','--target-env=vulkan1.1',s+'.spv','-o',s+'.spv'],check=True)
    out,r1,r2,size,kind,h=program(s+'.spv');high+=[len(code)//4+i for i in h];kinds[n]=kind;assert len(kind)<24
    programs+=struct.pack('<6I24s',len(code),r1,r2,*size,kind.encode());code+=out;code+=b'\0'*(-len(code)%256)
    out=open(s+'.spv','rb').read();vulkan+=struct.pack('<6I24s',len(spirv),len(out),0,*size,kind.encode());spirv+=out
def section(size,flow,app):
    images={};lists={};block=b''
    for l in data['graphs'][size][flow]:
        w=l.split('#')[0].split()
        if not w:continue
        if w[0]=='frame':assert 'x'.join(w[1:])==size;W,H=int(w[1]),int(w[2])
        elif w[0]=='block':block=bytes.fromhex(w[1]);assert w[2:]==['phase','20'] and len(block)==32
        elif w[0]=='image':images[w[1]]=(w[2],int(w[3]),int(w[4]),w[5])
        elif w[0]=='shader':assert w[1] in order and w[2]==w[1][1:]+'.ngs'
        elif w[0]=='list':now=lists[w[1],int(w[2])]=[]
        elif w[0]=='pass':now.append((w[1],int(w[2]),int(w[3]),{}))
        elif w[0]=='bind':
            b=now[-1][3];i=int(w[1]);b[i]=('U',None,0) if w[2]=='block' else ('S',w[3],(w[5]=='linear')|(w[4]=='zero')<<1) if w[2]=='read' else ('I',w[3],0)
    read={b[1] for l in lists.values() for p in l for b in p[3].values() if b[0]=='S'}
    # Images that are read before this frame wrote them carry something from frame to frame; they come first and start empty.
    early=set()
    for l in lists.values():
        w=set()
        for p in l:
            early|={i for k,i,_ in p[3].values() if k=='S' and i not in w};w|={i for k,i,_ in p[3].values() if k=='I'}
    number={};rows=b'';count=at=empty=0
    def add(name,offset):
        nonlocal rows,count
        f,w,h,_=images[name];rows+=struct.pack('<4I',offset,w,h,FORMAT[f][0]);count+=1;return count-1
    def bytes_of(name):f,w,h,_=images[name];return ((w*FORMAT[f][1]+255&~255)*h+0xfff)&~0xfff
    for n in sorted((n for n in images if images[n][3]=='work' and (n in early or n not in read)),key=lambda n:n not in early):
        number[n]=add(n,at);at+=bytes_of(n)
        if n in early:empty=at
    # The others only live between the passes of one frame. Every use gets a place of its own, so what does not depend on each other
    # can run together: 71 steps instead of 246. Places are used again when their last reader is done.
    def waves(l):
        now,wrote,seen,level_of,life={},{},{},[],[]
        for p in l:
            level=0;used=[]
            for k,i,_ in p[3].values():
                if i is None or images[i][3] not in('work',):continue
                if k=='S':level=max(level,life[now[i]][1]+1 if i in now else wrote.get(i,-1)+1)
                elif i in read and i in early:level=max(level,wrote.get(i,-1)+1,seen.get(i,-1)+1)
            names={}
            for b,(k,i,m) in p[3].items():
                if k=='S' and i in now:life[now[i]][2]=max(life[now[i]][2],level);names[b]=now[i]
                elif k=='S':seen[i]=max(seen.get(i,0),level)
            for b,(k,i,m) in p[3].items():
                if k=='I':
                    if i in read and i not in early:life.append([i,level,level]);now[i]=len(life)-1;names[b]=now[i]
                    else:wrote[i]=max(wrote.get(i,0),level)
            level_of.append((level,order.index(p[0]),len(level_of),p,names))
        return sorted(level_of,key=lambda x:x[:3]),life
    planned={k:waves(l) for k,l in lists.items()};first=at;places={}
    for k,(l,life) in planned.items():
        taken=[];places[k]=[0]*len(life)
        for v in sorted(range(len(life)),key=lambda v:(-bytes_of(life[v][0]),v)):
            n,a,b=life[v];size=bytes_of(n);spot=first
            for s,e in sorted((s,e) for s,e,c,d in taken if a<=d and c<=b):
                if s-spot>=size:break
                spot=max(spot,e)
            taken.append((spot,spot+size,a,b));at=max(at,spot+size);places[k][v]=add(n,spot)
    passes=binds=b'';counts=[]
    for key in (('real',0),('real',1),('added',0),('added',1)):
        l,_=planned[key];counts.append(len(l));last=0
        for level,s,_,(n,gx,gy,b),names in l:
            passes+=struct.pack('<6H',s,gx,gy,int(level!=last),len(binds)//4&0xffff,len(binds)//4>>16);last=level
            for i,k in enumerate(kinds[n]):
                if i in b:assert b[i][0]==k,(n,i)
                else:assert k=='B',(n,i)
                _,x,mode=b.get(i,('B',None,0));m=0 if x is None else places[key][names[i]] if i in names else GAME.get(images[x][3],number.get(x));assert m is not None,x
                binds+=struct.pack('<2H',m,mode)
    own,words,what=(spirv,[],vulkan) if app else (code,high,programs)
    head=[0x344c4b52,2,0,0,count,len(order),len(words),len(own),*counts,len(binds)//4,empty,at,W,H,int(app)]
    body=block+rows+what+struct.pack('<%dI'%len(words),*words)+passes+binds;head[2]=72+len(body)+len(own)
    out=struct.pack('<18I',*head)+body+own;s=2166136261
    for i in range(0,len(out),4):
        if i!=12:s=(s^struct.unpack_from('<I',out,i)[0])*16777619&0xffffffff
    out=out[:12]+struct.pack('<I',s)+out[16:]
    print(f'{W}x{H}','flow',flow+'%:',counts[0],'passes in',planned['real',0][0][-1][0]+1,'steps, images %.1f MB'%(at/2**20),'(RKFG Test)' if app else '')
    return out
to=sys.argv[2] if len(sys.argv)>2 else 'lsfg4.bin'
out=section('3840x2160','25' if light else '33',False)+section('2560x1440','33' if light else '50',False)+section('1920x1080','33' if light else '50',False)+section('1920x1080','50',True)
open(to,'wb').write(out);print(to,len(out),'bytes')
if os.environ.get('KEEP'):subprocess.run(['cp','-r',t+'/.',os.environ['KEEP']])
