"""RKFG – a szükséges verziók ellenőrzött letöltése. Csak a helyi munkamappába ír."""
from pathlib import Path
import os,hashlib,subprocess,sys,tempfile,shutil

root=Path(__file__).resolve().parents[2]
base=root.parent
cache=base/'cache'
cache.mkdir(exist_ok=True)
sdkrev='611893fc25ef3e138f5bc2c90d829d8b58174cd2'
vkrev='f410e67a0241b3e8edcdbcd2a9b285dfc4a412ed'
mesarev='1ba9874f478657ccf6da72ce55f0260164cc0bd0'
radvrev='b83202be73e930050e00de0f1b4d9ec46c0391bf'
def run(*args,cwd=None):
    subprocess.run(args,cwd=cwd,check=True)
def get(url,sha):
    path=cache/sha
    def verified(p):
        return p.is_file() and hashlib.sha256(p.read_bytes()).hexdigest()==sha
    if not verified(path):
        print('Letöltés',url,flush=True)
        tmp=path.with_suffix('.partial')
        run('curl','-fLsS','--proto','=https','--proto-redir','=https','--retry','3','--connect-timeout','20',url,'-o',tmp)
        if not verified(tmp):raise SystemExit('Eltérő SHA-256, leállás: '+url)
        tmp.replace(path)
    return path
def project(name,revision,sha,folder=None):
    dest=base/(folder or name)
    stamp=dest/'.rkfg-revision'
    if stamp.is_file() and stamp.read_text().strip()==revision:return dest
    if dest.exists():raise SystemExit('Más verzió vagy hiányos mappa: '+str(dest))
    path=get(f'https://codeload.github.com/mihawk-99/{name}/tar.gz/{revision}',sha)
    with tempfile.TemporaryDirectory(dir=base) as tmp:
        path2=Path(tmp)/'tree'
        path2.mkdir()
        run('tar','-xzf',path,'--strip-components=1','-C',path2)
        (path2/'.rkfg-revision').write_text(revision+'\n')
        path2.rename(dest)
    return dest
def sdk(src,revision,build):
    native=build/'.deps/native'
    native.mkdir(parents=True,exist_ok=True)
    release=get('https://github.com/ps5-payload-dev/sdk/releases/download/v0.42/ps5-payload-sdk.zip',
                '8cfbc7cd5811e719eb4f0c47eea668d3dc7b40bc8ab11c4a5031d40c23ec02da')
    shutil.copyfile(release,native/'ps5-payload-sdk.zip')
    run('bash',src/'platform/tools/setup-sdk.sh',native/'ps5-payload-sdk',revision,native)
def full():
    vk=project('PS5_Vulkan',vkrev,'8e023168e1dfcbd922b04d8002fa5fe30af80bf85194dedc515a2f73515bf1ec')
    mesa=project('PS5_Mesa',mesarev,'703b2640316a13ddd7c7955a97cd24860f5e14ec4b891faba7c5ddafc7194b8d')
    sdk(project('PS5_PayloadSDK',radvrev,'bacc1da38a413ad19039ca666362e134076d5e9e0275a83557568d684979fbe2','driver-sdk'),radvrev,vk)
    z=vk/'.deps/native/zlib'
    z.mkdir(exist_ok=True)
    shutil.copyfile(get('https://zlib.net/fossils/zlib-1.3.2.tar.gz','bb329a0a2cd0274d05519d61c667c062e06990d72e125ee2dfa8de64f0119d16'),z/'zlib-1.3.2.tar.gz')
    if not (vk/'runtime/libc.prx').exists() or not (vk/'build/runtime-shim/ps5-native-tool').exists():
        run('make','libc',cwd=vk)
    (vk/'build/host').mkdir(exist_ok=True)
    shutil.copy2(vk/'build/runtime-shim/ps5-native-tool',vk/'build/host/ps5-native-tool')
    # A Git-export helyett ugyanazt a rögzített, ellenőrzött forrásarchívumot adjuk át.
    # A fordítás, az SDK és a linkelés beállításai a gyártó scriptjéből jönnek.
    work=vk/'.deps/work'
    work.mkdir(exist_ok=True)
    src=work/'radv-src'
    if not src.exists():src.symlink_to(mesa,target_is_directory=True)
    if src.resolve()!=mesa.resolve():raise SystemExit('Másik Mesa forrás van beállítva')
    pack=mesa/'subprojects/packagecache'
    pack.mkdir(exist_ok=True)
    shutil.copyfile(get('https://github.com/mesonbuild/wrapdb/releases/download/zlib_1.3.1-1/zlib-1.3.1.tar.gz','9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23'),pack/'zlib-1.3.1.tar.gz')
    shutil.copyfile(get('https://wrapdb.mesonbuild.com/v2/zlib_1.3.1-1/get_patch','e79b98eb24a75392009cec6f99ca5cdca9881ff20bfa174e8b8926d5c7a47095'),pack/'zlib_1.3.1-1_patch.zip')
    srcscript=(vk/'tools/build-radv.sh').read_text()
    assert mesarev in srcscript
    dest=vk/'tools/build-archive.sh'
    dest.write_text(srcscript[:srcscript.index('git -C "$mesa_fork" cat-file')]+srcscript[srcscript.index('# poly') :])
    run('bash',dest,'release',cwd=vk)
if __name__=='__main__':
    os.environ.pop('PS5_MESA_REVISION',None)
    sdk(project('PS5_PayloadSDK',sdkrev,'5a822f0fe47edc9e3ced34e8744461f76425e9104b4439d68ee2d7b3f801cb15'),sdkrev,root)
    if '--objects' not in sys.argv:full()
