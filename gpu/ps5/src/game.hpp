#pragma once
#include "profile.hpp"
#include "link.hpp"
namespace rkfg {
// A játék maga jelentkezik. A program kizárólag helyi csomagokat kezel.
constexpr unsigned gameTag=0x524b0301;
struct GameFrame {Stats stats;Profile profile;unsigned change=0,kind=1,hasImage=0;uint8_t luma[576]{};};
// Optional extension for applications that draw their own RKFG monitor.
struct IdentifiedFrame{GameFrame frame{};char title[12]{};uint32_t overlay=0;};
static_assert(sizeof(IdentifiedFrame)==sizeof(GameFrame)+16);
struct Reply{unsigned tag=gameTag,seq=0,ack=0,watch=0;Profile profile;};
class GameLink{
    int fd=-1;
    unsigned seq=0,change=0,ack=0,latest=0,preview=0;
    double seen=-100;
    Profile prev{};
public:
    unsigned webPort=0;
    bool remoteTest=false;
    bool connected=false;
    ~GameLink(){if(fd>=0)close(fd);}
    void frame(Control& c,double now,bool generated,bool playing,int sourceDraw=-1){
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
        IdentifiedFrame message{};
        auto& f=message.frame;auto& s=f.stats;
        s.magic=gameTag;s.seq=++seq;s.time=now;s.generated=generated;s.source=sourceDraw<0?!generated:sourceDraw;s.reserved=c.menu?32:0;
        s.work=c.work;s.scale=c.applied;s.low=c.lowActive;s.error=c.amdError?2:c.failed;
        s.gpuMs=c.gpuMs;s.fgMs=c.ms;s.cpu=c.cpu;s.cpuMs=c.cpuMs;s.ram=c.ram;s.peak=c.peak;
        s.pace=c.paceMs;s.wait=c.waitMs;s.modelMiB=int(c.bytes/1048576);
        f.profile=local;f.change=change!=ack?change:0;f.kind=playing?2:1;
        if(c.previewId!=preview&&c.preview.size()==62208){
            f.hasImage=1;preview=c.previewId;
            for(int i=0;i<576;i++){
                auto p=(const unsigned char*)c.preview.data()+3*((6*(i/32)+3)*192+6*(i%32)+3);
                f.luma[i]=(54*p[0]+183*p[1]+19*p[2])>>8;
            }
        }
        if(c.appTitle.size()==9){
            memcpy(message.title,c.appTitle.data(),9);
            message.overlay=c.overlayCapable?(c.overlayFrame?2u:1u):0u;
            send(fd,&message,sizeof message,MSG_DONTWAIT);
        }else send(fd,&f,sizeof f,MSG_DONTWAIT);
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
            if(r.watch&1)c.watchUntil=now+1;
            if(ack!=change&&r.ack!=change)continue;
            ack=change;r.profile.apply(c);prev=r.profile;
        }
    }
};
}
