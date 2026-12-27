#pragma once
#include "profile.hpp"
#include <sys/stat.h>
#include <cstdio>
#include <unistd.h>
#include <fcntl.h>
namespace rkfg {
#ifdef VK_EXAMPLE_PS5
#define RKDIR "/data/RKFG"
#else
#define RKDIR "./rkfg-state"
#endif
struct FileData{
    unsigned tag=0x524b0300;
    Profile p{};
    unsigned check=0;
    unsigned checksum()const{
        unsigned v=tag;
        auto b=reinterpret_cast<const unsigned char*>(&p);
        for(unsigned i=0;i<sizeof p;++i)v=v*31+b[i];
        return v;
    }
};
struct Store{
    Profile prev{}; double due=-1;
    void load(Control& c){
        mkdir(RKDIR,0755);
        FileData d;FILE* f=fopen(RKDIR "/profile.bin","rb");
        if(f){
            bool ok=fread(&d,1,sizeof d,f)==sizeof d&&fgetc(f)==EOF&&d.tag==FileData{}.tag&&d.check==d.checksum();
            fclose(f);
            // Verify the original bytes first. Fixed 2x is derived from base FPS.
            bool migrate=d.p.target==80||d.p.reserved==1;
            if(d.p.target==80)d.p.target=90;
            if(ok&&d.p.valid()){
                d.p.apply(c);c.saved=migrate?2:1;
                if(migrate)due=0;
            }else c.saved=-1;
        }
        prev=Profile::get(c);
    }
    // Írás csak változás után, az előző fájl az átnevezésig érintetlen.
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
