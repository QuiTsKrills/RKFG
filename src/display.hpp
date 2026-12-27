// SPDX-License-Identifier: GPL-3.0-or-later
// DCE query ABI and status.kv keys from X1NONs/PrefBar 0.4.2 (GPL-3.0).
// Only measure display flips. Never infer game simulation rate or generated frames.
#pragma once
#include "rkfg_web.hpp"
#include "store.hpp"
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cerrno>
namespace rkfg {
struct FlipSample {
    double start=-1;
    uint64_t count=0;
    double add(double now,uint64_t value){
        double dt=now-start;
        bool ok=start>=0&&dt>=.49&&dt<=2.5&&value>count;
        double fps=ok?double(value-count)/dt:-1;
        start=now;count=value;
        return fps>=1&&fps<=125?std::round(fps*10)/10:-1;
    }
};
class Display {
    int fd=-1;
    double next=0,reopen=0;
    FlipSample sample;
    std::string lastTitle;
    static std::string readSmall(const char *file){
        FILE* f=fopen(file,"rb");if(!f)return {};
        char buf[8193];size_t n=fread(buf,1,sizeof buf,f);
        bool ok=n<sizeof buf&&!ferror(f);fclose(f);
        return ok?std::string(buf,n):std::string{};
    }
    static size_t key(const std::string& data,const std::string& name){
        auto pos=data.find(name+"=");
        while(pos!=std::string::npos&&pos&&data[pos-1]!='\n')pos=data.find(name+"=",pos+1);
        return pos==std::string::npos?pos:pos+name.size()+1;
    }
    static double number(const std::string& data,const std::string& name){
        auto pos=key(data,name);if(pos==std::string::npos)return -1;
        const char* p=data.c_str()+pos;char* end=nullptr;
        double n=strtod(p,&end);
        return end!=p&&(*end==0||*end=='\n'||*end=='\r')&&std::isfinite(n)?n:-1;
    }
    // Persist only unacknowledged choices. Never take ownership of future edits.
    static bool queueChoice(int n){
        const char* tmp=RKDIR "/game-overlay.tmp";
        int h=open(tmp,O_CREAT|O_TRUNC|O_NOFOLLOW|O_WRONLY,0600);
        if(h<0)return false;
        char value=char('0'+n);
        bool ok=write(h,&value,1)==1&&fsync(h)==0;
        ok=close(h)==0&&ok&&rename(tmp,RKDIR "/game-overlay.pending")==0;
        if(!ok)unlink(tmp);
        return ok;
    }
    // PrefBar 0.4.2 reads a complete document. Leave cooling, input and
    // notification preferences and all unknown options unchanged.
    static bool save(std::string body,bool enabled){
        auto set=[&](const char* name,int value){
            size_t i=key(body,name);
            if(i>=body.size()||body[i]<'0'||body[i]>'3'||
                (i+1<body.size()&&body[i+1]!='\r'&&body[i+1]!='\n'))return false;
            body[i]=char('0'+value);return true;
        };
        if(!set("overlay",enabled))return false;
        if(enabled){
            if(!set("show_fps",1)||!set("overlay_corner",1)||!set("overlay_horizontal",0))return false;
            for(auto name:{"show_frametime","show_1percent_low","show_cpu_usage","show_cpu_temp",
                "show_cpu_clock","show_gpu_temp","show_gpu_clock","show_fan_duty",
                "show_ram","show_vram","show_power","show_m2_temp"})
                if(key(body,name)!=std::string::npos&&!set(name,0))return false;
        }
        int sock=socket(AF_INET,SOCK_STREAM,0);if(sock<0)return false;
        struct Guard{int s;~Guard(){close(s);}} guard{sock};
        if(fcntl(sock,F_SETFL,O_NONBLOCK)<0)return false;
        sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(8998);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
#ifdef VK_EXAMPLE_PS5
        a.sin_len=sizeof a;
#endif
        if(connect(sock,(sockaddr*)&a,sizeof a)<0&&errno!=EINPROGRESS)return false;
        auto ready=[&](short ev){pollfd p{sock,ev,0};return poll(&p,1,100)>0&&(p.revents&ev);};
        std::string req="PUT /api/v1/config HTTP/1.1\r\nHost: 127.0.0.1:8998\r\nContent-Type: text/plain\r\nConnection: close\r\nContent-Length: "+std::to_string(body.size())+"\r\n\r\n"+body;
        for(int i=0;i<4&&!req.empty();i++){
            if(!ready(POLLOUT))return false;
            auto n=send(sock,req.data(),req.size(),MSG_NOSIGNAL);if(n<=0)return false;
            req.erase(0,n);
        }
        if(!req.empty())return false;
        std::string reply;
        for(int i=0;i<5&&ready(POLLIN);i++){
            char b[1024];auto n=recv(sock,b,sizeof b,0);if(n<=0)break;
            reply.append(b,n);
            if(reply.rfind("HTTP/1.1 200 ",0)==0&&reply.find("\"saved\":true")!=std::string::npos)return true;
        }
        return false;
    }
    double flips(double now){
#ifdef VK_EXAMPLE_PS5
        if(fd<0&&now>=reopen){fd=open("/dev/dce",O_RDWR);reopen=now+5;}
        if(fd>=0){
            alignas(16) uint64_t out[32]{};
            uint64_t query[6]={0x10000000aULL,0x8000000000ULL,uintptr_t(out)};
            if(ioctl(fd,0x80308217UL,query)==0)return sample.add(now,out[1]);
            close(fd);fd=-1;reopen=now+5;
        }
#endif
        sample.start=-1;return -1;
    }
public:
    ~Display(){if(fd>=0)close(fd);}
    void tick(Control& c,double now){
        if(!loaded){
            loaded=true;
            auto value=readSmall(RKDIR "/game-overlay.pending");
            if(value=="0"||value=="1")c.prefPending=value[0]-'0';
        }
        if(c.online){c.displayFps=-1;c.displaySource=0;sample.start=-1;next=0;}
        if(now<next&&c.prefRequest<0)return;
        if(c.online&&now<check&&c.prefRequest<0)return;
        check=now+1;
#ifdef VK_EXAMPLE_PS5
        const std::string root="/data/prefbar/";
#else
        const std::string root="rkfg-state/prefbar/";
#endif
        auto status=readSmall((root+"status.kv").c_str());
        double age=double(time(nullptr))-number(status,"ts");
        c.prefLive=age>=0&&age<=4;
        if(c.prefRequest>=0){
            if(queueChoice(c.prefRequest)){
                c.prefPending=c.prefRequest;c.prefResult=0;retry=0;
            }else c.prefResult=-2;
            c.prefRequest=-1;
        }
        auto config=readSmall((root+"prefbar.conf").c_str());
        c.prefEnabled=number(config,"overlay")==1&&number(config,"show_fps")==1;
        // The API can be ready before the first game telemetry sample.
        if(c.prefPending>=0&&!config.empty()&&now>=retry){
            retry=now+5;
            if(save(config,c.prefPending==1)){
                c.prefEnabled=c.prefPending==1;
                c.prefResult=1;c.prefPending=-1;
                unlink(RKDIR "/game-overlay.pending");
            }else c.prefResult=-1;
        }
        if(c.online||now<next)return;
        next=now+1;
        if(lastTitle!=c.appTitle){lastTitle=c.appTitle;sample.start=-1;}
        double fps=c.prefLive&&number(status,"idle")==0?number(status,"fps"):-1;
        if(fps>0&&fps<=125){
            c.displaySource=2;c.displayFps=fps;sample.start=-1;
        }else{
            c.displayFps=flips(now);c.displaySource=c.displayFps>0?1:0;
        }
    }
private:
    double check=0,retry=0;bool loaded=false;
};
}
