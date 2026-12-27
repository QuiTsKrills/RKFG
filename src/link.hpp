// RKFG 0.2.1 • GPL-3.0-or-later. Csak helyi, kis méretű adatcsomagok.
// A képek és a Vulkan-objektumok végig a képet előállító programban maradnak.
#pragma once
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <cstdint>
namespace rkfg {
constexpr uint32_t version=0x524b0200;
struct Stats{
    uint32_t magic=version,seq=0;
    double time=0; // monoton idő másodpercben a beküldésnél
    float gpuMs=-1,fgMs=-1,cpu=-1,cpuMs=-1,ram=-1,peak=-1,pace=-1,wait=-1;
    int32_t source=0,generated=0,work=0,scale=0,modelMiB=0,low=0,error=0,reserved=0;
};
// Opcionális diagnosztikai minták, kizárólag loopback hálózaton.
struct SamplePacket{Stats stats;uint8_t luma[576];};
static_assert(sizeof(SamplePacket)==656);
struct Settings{
    uint32_t magic=version,seq=0;
    int32_t engine=0,base=30,target=30,quality=540,scale=0,sharp=0,guard=0,dynamic=0,cut=0,reserved=0,low=0,mini=0;
    unsigned width()const{return scale==1?1280:scale==2?1129:scale==3?960:1920;}
    unsigned height()const{return scale==1?720:scale==2?635:scale==3?540:1080;}
};
static_assert(sizeof(Stats)==80&&sizeof(Settings)==56);
inline sockaddr_in localAddress(){
    sockaddr_in a{};
#if defined(__FreeBSD__) || defined(__PROSPERO__) || defined(VK_EXAMPLE_PS5)
    a.sin_len=sizeof(a);
#endif
    a.sin_family=AF_INET;a.sin_port=htons(8775);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);return a;
}
// A forrás a saját képkockája után hívja. Nincs hálózati várakozás.
class Client{
    int fd=-1;
    uint32_t seq=0;
    double last=-1;
public:
    Settings settings{};
    Client()=default;
    Client(const Client&)=delete;
    Client& operator=(const Client&)=delete;
    ~Client(){if(fd>=0)close(fd);}
    bool update(Stats s,const uint8_t* rgba=nullptr){
        if(fd<0){
            fd=socket(AF_INET,SOCK_DGRAM,0);
            auto addr=localAddress();
            if(fd<0)return false;
            if(connect(fd,(sockaddr*)&addr,sizeof addr)<0){close(fd);fd=-1;return false;}
        }
        s.seq=++seq;
        if(rgba){
            SamplePacket p{};p.stats=s;
            for(unsigned i=0;i<576;++i){
                auto c=rgba+i*4;
                p.luma[i]=(54*c[0]+183*c[1]+19*c[2]+128)>>8;
            }
            send(fd,&p,sizeof p,MSG_DONTWAIT);
        }else send(fd,&s,sizeof s,MSG_DONTWAIT);
        for(int i=0;i<16;++i){
            Settings next{};
            auto n=recv(fd,&next,sizeof next,MSG_DONTWAIT);
            if(n<0)break;
            if(n==sizeof next&&next.magic==version&&int32_t(next.seq-settings.seq)>0&&next.scale>=0&&next.scale<=3){
                settings=next;last=s.time;
            }
        }
        if(last<0||s.time-last>2){settings={};return false;}
        return true;
    }
};
}
