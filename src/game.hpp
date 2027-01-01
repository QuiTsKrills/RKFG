#pragma once
#include "profile.hpp"
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <cstdint>
namespace rkfg {
// RKFG Test reports here; only small packets on this console.
constexpr unsigned gameTag=0x524b0890;
struct Stats{
    uint32_t magic=gameTag,seq=0;
    double time=0; // seconds, monotonic
    float gpuMs=-1,fgMs=-1,cpu=-1,cpuMs=-1,ram=-1,peak=-1,pace=-1,wait=-1;
    int32_t source=0,generated=0,work=0,scale=0,modelMiB=0,low=0,error=0,menu=0;
};
struct GameFrame{Stats stats;Profile profile;unsigned change=0;char title[12]{};};
inline sockaddr_in localAddress(){
    sockaddr_in a{};
#if defined(__FreeBSD__) || defined(__PROSPERO__) || defined(VK_EXAMPLE_PS5)
    a.sin_len=sizeof(a);
#endif
    a.sin_family=AF_INET;a.sin_port=htons(8775);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);return a;
}
struct Reply{unsigned tag=gameTag,seq=0,ack=0,watch=0;Profile profile;};
class GameLink{
    int fd=-1;
    unsigned seq=0,change=0,ack=0,latest=0;
    double seen=-100;
    Profile prev{};
public:
    unsigned webPort=0;
    bool remoteTest=false;
    bool connected=false;
    ~GameLink(){if(fd>=0)close(fd);}
    void frame(Control& c,double now,bool generated,int sourceDraw=-1){
        if(fd<0){
            fd=socket(AF_INET,SOCK_DGRAM,0);
            auto addr=localAddress();
            if(fd<0)return;
            if(connect(fd,(sockaddr*)&addr,sizeof addr)){close(fd);fd=-1;return;}
        }
        if(now-seen>2){connected=false;ack=change;remoteTest=false;}
        auto local=Profile::get(c);
        if(connected&&local!=prev)++change;
        prev=local;
        GameFrame f{};auto& s=f.stats;
        s.seq=++seq;s.time=now;s.generated=generated;s.source=sourceDraw<0?!generated:sourceDraw;s.menu=c.menu;
        s.work=c.work;s.scale=c.applied;s.low=c.lowActive;s.error=c.amdError?2:c.failed;
        s.gpuMs=c.gpuMs;s.fgMs=c.ms;s.cpu=c.cpu;s.cpuMs=c.cpuMs;s.ram=c.ram;s.peak=c.peak;
        s.pace=c.paceMs;s.wait=c.waitMs;s.modelMiB=int(c.bytes/1048576);
        f.profile=local;f.change=change!=ack?change:0;
        if(c.appTitle.size()==9)memcpy(f.title,c.appTitle.data(),9);
        send(fd,&f,sizeof f,MSG_DONTWAIT);
        // A konzolon végzett módosítást a visszaigazolásig megismételjük.
        for(int i=0;i<32;i++){
            Reply r{};
            auto n=recv(fd,&r,sizeof r,MSG_DONTWAIT);
            if(n<0)break;
            if(n!=sizeof r||r.tag!=gameTag||r.seq<=latest||r.seq>seq||seq-r.seq>120||!r.profile.valid())continue;
            latest=r.seq;seen=now;connected=true;
            // A felső bitekben a tényleges HTTP-port, az alsó bit az előnézet.
            remoteTest=(r.watch&0x20000u)!=0;
            unsigned port=(r.watch>>1)&65535;
            webPort=port>=8765&&port<=8774?port:0;
            if(ack!=change&&r.ack!=change)continue;
            ack=change;prev=r.profile.withSwitch(c);prev.apply(c);
        }
    }
};
}
