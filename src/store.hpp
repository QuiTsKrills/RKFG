#pragma once
#include "profile.hpp"
#include <sys/stat.h>
#include <cstdio>
#include <cstring>
#include <unistd.h>
#include <fcntl.h>
namespace rkfg {
#ifdef VK_EXAMPLE_PS5
#define RKDIR "/data/RKFG"
#else
#define RKDIR "./rkfg-state"
#endif
constexpr unsigned profileTag=0x524b0360; /* profile gained the overlay bit */
constexpr unsigned profileTagOld=0x524b0300;
inline unsigned profileChecksum(unsigned tag,const Profile& p,unsigned n){
    unsigned v=tag;
    auto b=reinterpret_cast<const unsigned char*>(&p);
    for(unsigned i=0;i<n;++i)v=v*31+b[i];
    return v;
}
// 0.3.5 layout: the same fields without the trailing overlay int.
struct ProfilePrev{
    int mode,fsr,base,target,quality,upscale,aq,sharp,guard,dynamic,cut,reserved,low,mini;
};
static_assert(sizeof(ProfilePrev)+4==sizeof(Profile));
struct FileData{
    unsigned tag=profileTag;
    Profile p{};
    unsigned check=0;
    unsigned checksum()const{return profileChecksum(tag,p,sizeof p);}
};
struct Store{
    Profile prev{}; double due=-1;
    // Fixed 2x is derived from base FPS; migrate it to an adaptive target.
    void accept(Control& c,const Profile& d,bool migrated){
        bool migrate=migrated||d.reserved==1;
        if(!migrate&&d.valid()){d.apply(c);c.saved=1;return;}
        // Shift the frozen 80 FPS target to 90 during migration.
        Profile m=d;if(migrated&&m.target==80)m.target=90;m.reserved=0;
        if(m.valid()){m.apply(c);c.saved=2;due=0;}else c.saved=-1;
    }
    void load(Control& c){
        mkdir(RKDIR,0755);
        unsigned char raw[sizeof(FileData)+8]{};
        FILE* f=fopen(RKDIR "/profile.bin","rb");
        size_t n=f?fread(raw,1,sizeof raw,f):0;
        bool eof=f&&fgetc(f)==EOF;if(f)fclose(f);
        if(n==sizeof(FileData)&&eof){
            FileData d;memcpy(&d,raw,sizeof d);
            if(d.tag!=profileTag||d.check!=d.checksum())c.saved=-1;
            else accept(c,d.p,false);
        }else if(n==sizeof(ProfilePrev)+8&&eof){
            unsigned tag=0;memcpy(&tag,raw,4);
            ProfilePrev old;memcpy(&old,raw+4,sizeof old);
            unsigned check=0;memcpy(&check,raw+4+sizeof old,4);
            Profile d;memcpy(&d,raw+4,sizeof old);
            memcpy(reinterpret_cast<unsigned char*>(&d)+sizeof old,"\3\0\0\0",sizeof(int)); /* default on */
            if(tag!=profileTagOld||check!=profileChecksum(tag,d,sizeof old))c.saved=-1;
            else accept(c,d,true);
        }else if(n)c.saved=-1;
        prev=Profile::get(c);
    }
    // Write only after a change; the previous file stays intact until rename.
    void tick(Control& c,double t,bool force=false){
        auto p=Profile::get(c);
        if(p!=prev){prev=p;due=t+.45;c.saved=2;}
        if(due<0||(!force&&t<due))return;
        FileData d;d.p=p;d.check=d.checksum();
        const char* tmp=RKDIR "/profile.tmp";
        int fd=open(tmp,O_CREAT|O_TRUNC|O_WRONLY|O_NOFOLLOW,0600);
        bool ok=false;
        if(fd>=0){
            ok=p.valid()&&write(fd,&d,sizeof d)==sizeof d&&fsync(fd)==0;
            ok=close(fd)==0&&ok&&rename(tmp,RKDIR "/profile.bin")==0;
        }
        if(!ok)unlink(tmp);
        c.saved=ok?1:-1;due=ok?-1:t+10;
    }
};
}
