// RKFG 0.3.5 • GPL-3.0-or-later. Nincs tesztjelenet, nincs saját VideoOut.
#include "rkfg_web.hpp"
#include "game.hpp"
#include "store.hpp"
#include "bundle.hpp"
#include "identity.hpp"
#include "display.hpp"
#include "registration.hpp"
#include <time.h>
#include <sys/resource.h>
#include <cstdio>
#include <poll.h>
using namespace rkfg;
static double seconds(){
    timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;
}
static bool valid(float v){return std::isfinite(v)&&v>=0&&v<1e6;}
static double metric(float v){return valid(v)?v:-1;}
struct Source{
    uint8_t before[576]{};
    double sampled=-1;
    void expire(Control& c){
        c.preview.clear();c.imageSamples=0;c.change=-1;sampled=-1;
        std::fill_n(before,576,0);
    }
    unsigned ack=0;uint16_t port=0;
    uint32_t seq=0;
    double seen=0,start=0,last=-1,cooldown=0;
    int count=0,real=0,gen=0,busy=0,freeCount=0,ngpu=0;
    double gpu=0;
    void adapt(Control& c,double t){
        if(c.menu||!c.aq||!c.upscale||c.bench==1||c.failed||c.gpuMs<=0||c.applied!=c.upscale||t<cooldown){
            busy=freeCount=0;return;
        }
        // Egy másodperces átlagok. Két túlterhelt vagy öt könnyű ablak kell a váltáshoz.
        double load=c.gpuMs*c.rate()/1000.;
        busy=load>.94?busy+1:0;freeCount=load<.68?freeCount+1:0;
        if((busy>=2&&c.upscale<3)||(freeCount>=5&&c.upscale>1)){
            c.upscale+=busy>=2?1:-1;busy=freeCount=0;cooldown=t+3;
        }
    }
    void disconnect(Control& c){
        expire(c);c.appTitle.clear();c.detection=0;c.overlayFrame=c.overlayCapable=false;c.menu=false;c.gameKind=0;*this=Source{};c.online=false;c.failed=c.amdError=c.lowActive=false;c.bytes=0;
        c.cpu=c.cpuMs=c.ram=c.peak=c.waitMs=c.lowFps=c.gpu=c.gpuMs=c.ms=c.paceMs=-1;
        c.outFps=c.realFps=c.genFps=c.cpuSource=c.applied=c.samples=0;c.previous=-1;
        if(c.bench==1)c.bench=0;
        c.resetMeter();
    }
    void receive(int fd,Control& c,double now,unsigned httpPort){
        IdentifiedFrame message{};auto& f=message.frame;SamplePacket packet{};sockaddr_in addr{};socklen_t n=sizeof addr;
        auto received=recvfrom(fd,&message,sizeof message,MSG_DONTWAIT,(sockaddr*)&addr,&n);
        auto& s=f.stats;
        bool identified=received==sizeof message&&s.magic==gameTag;
        if(identified&&(message.title[9]!=0||!validTitle(std::string(message.title,9))||message.overlay>2))return;
        bool game=(identified||received==sizeof f)&&s.magic==gameTag;
        if(game){
            if(!f.profile.valid()||f.kind<1||f.kind>2||f.hasImage>1)return;
            if(f.hasImage)memcpy(packet.luma,f.luma,576);
        }else if((received!=sizeof s&&received!=sizeof packet)||s.magic!=version)return;
        else if(received==sizeof packet)memcpy(&packet,&f,sizeof packet);
        if(addr.sin_addr.s_addr!=htonl(INADDR_LOOPBACK)||
            !std::isfinite(s.time)||s.time<0||s.time>1e11||s.scale<0||s.scale>3||
            (s.work!=0&&s.work!=540&&s.work!=720&&s.work!=900&&s.work!=1080&&s.work!=1440)||
            (port&&(port!=addr.sin_port||int32_t(s.seq-seq)<=0||s.time<=last)))return;
        bool first=!port;if(first){port=addr.sin_port;start=s.time;c.online=true;}
        c.appTitle=identified?std::string(message.title,9):"";
        c.detection=identified?2:0;
        c.overlayCapable=identified&&message.overlay!=0;
        c.overlayFrame=c.overlayCapable&&message.overlay==2;
        bool menu=game&&s.reserved==32;
        if(menu!=c.menu){
            c.menu=menu;start=s.time;count=real=gen=ngpu=0;gpu=0;first=true;
            c.realFps=c.genFps=c.outFps=c.samples=0;c.previous=-1;c.lowFps=-1;c.resetMeter();
            c.gpu=c.gpuMs=-1;busy=freeCount=0;
        }
        if(game){
            c.gameKind=f.kind;
            if(!first&&f.change>ack){f.profile.apply(c);ack=f.change;}
        }
        if(received==sizeof packet||(game&&f.hasImage)){
            unsigned delta=0;
            for(int i=0;i<576;++i){
                delta+=std::abs(int(before[i])-int(packet.luma[i]));
                before[i]=packet.luma[i];
            }
            if(c.imageSamples)c.change=delta*100./(576*255);
            if(c.imageSamples<1000000000)++c.imageSamples;
            if(now<=c.watchUntil){
                c.preview.resize(576*3);
                for(unsigned i=0;i<576;i++)for(unsigned j=0;j<3;j++)c.preview[i*3+j]=char(packet.luma[i]);
                ++c.previewId;c.previewTime=now;
            }
            sampled=now;
        }
        seen=now;seq=s.seq;last=s.time;c.applied=s.scale;
        c.lowActive=s.low!=0;c.failed=s.error!=0;c.amdError=s.error==2;
        c.cpu=metric(s.cpu);c.cpuSource=c.cpu>=0?1:0;c.cpuMs=metric(s.cpuMs);
        c.ram=metric(s.ram);c.peak=metric(s.peak);c.paceMs=metric(s.pace);c.waitMs=metric(s.wait);
        c.bytes=uint64_t(std::max(0,s.modelMiB))*1048576;
        if(s.work&&c.work!=s.work){c.work=s.work;c.resetMeter();}
        if(valid(s.fgMs)&&c.mode!=Mode::off)c.measure(s.fgMs);
        if(!menu||c.bench!=1)c.sample(s.time,true);
        if(!first){++count;real+=s.source!=0;gen+=s.generated!=0;}
        if(valid(s.gpuMs)){gpu+=s.gpuMs;++ngpu;}
        double dt=s.time-start;
        if(dt>=1.){
            c.outFps=int(count/dt+.5);c.genFps=int(gen/dt+.5);c.realFps=int(real/dt+.5);
            c.gpuMs=ngpu?gpu/ngpu:-1;c.gpu=ngpu?std::min(100.,gpu/(dt*10.)):-1;
            c.refreshLow();if(!game)c.tuneProcessing(s.time);adapt(c,s.time);count=gen=real=ngpu=0;gpu=0;start=s.time;
        }
        if(game){
            Reply r{};r.seq=seq;r.profile=Profile::get(c);r.ack=ack;r.watch=(c.bench==1?0x20000u:0)|(httpPort<<1)|unsigned(now<c.watchUntil);
            sendto(fd,&r,sizeof r,MSG_DONTWAIT,(sockaddr*)&addr,n);
            return;
        }
        Settings r{};r.seq=seq;r.engine=c.mode==Mode::off?0:c.fsr?2:1;
        r.base=c.base;r.target=c.rate();r.quality=c.desired();r.scale=c.upscale;
        r.sharp=c.sharp;r.guard=c.guard;r.dynamic=c.dynamic;r.low=c.low;r.mini=c.mini;r.cut=c.cut;
        sendto(fd,&r,sizeof r,MSG_DONTWAIT,(sockaddr*)&addr,n);
    }
};
#include <cerrno>
#ifdef VK_EXAMPLE_PS5
// A PS5 Payload SDK hello_world mintája szerinti értesítési formátum.
struct Notice { char reserved[45]; char message[3075]; };
extern "C" int sceKernelSendNotificationRequest(int,Notice*,size_t,int);
#endif
static void notify(const char* text){
#ifdef VK_EXAMPLE_PS5
    Notice n{};
    snprintf(n.message,sizeof n.message,"%s",text);
    sceKernelSendNotificationRequest(0,&n,sizeof n,0);
#else
    fprintf(stderr,"%s\n",text);
#endif
}
static int openBridge(){
    int fd=socket(AF_INET,SOCK_DGRAM,0);
    if(fd<0)return -1;
    auto a=localAddress();
    if(bind(fd,(sockaddr*)&a,sizeof a)==0)return fd;
    close(fd);return -1;
}
int main(){
    Control c;c.available=true;
    Display display;TitleHints hints;Web web;Source source;Store store;store.load(c);Bundle bundle;
#ifdef VK_EXAMPLE_PS5
    constexpr bool local=false;
#else
    constexpr bool local=true;
#endif
    // A telefonos felület önállóan is működik, a helyi adatport később is felállhat.
    int fd=-1,attempts=0;
    double nextBridge=0;
    bool announced=false;double lastMeasure=-1,lastCpu=-1;
    for(;;){
        if(!web.active()){
            if(!web.start(local)){
                if(++attempts==5){
                    char message[120];
                    snprintf(message,sizeof message,"RKFG web error (%s, %d)",web.status(),web.error());
                    notify(message);
                    if(fd>=0)close(fd);
                    return 3;
                }
                usleep(500000);
                continue;
            }
            attempts=0;
            if(!announced){
                char msg[128];snprintf(msg,sizeof msg,"RKFG started · Web %d",web.port());notify(msg);
                errno=0;bundle.start(c);
                if(c.appState<0){c.installErr=errno;c.installStep=1;}
                announced=true;
            }
#ifndef VK_EXAMPLE_PS5
            printf("RKFG 0.3.5 HTTP %d\n",web.port());fflush(stdout);
#endif
        }
        double now=seconds();
        if(now-lastMeasure>=1){
            struct rusage usage{};c.serviceCpu=-1;
            if(getrusage(RUSAGE_SELF,&usage)==0){
                double cpu=usage.ru_utime.tv_sec+usage.ru_stime.tv_sec+(usage.ru_utime.tv_usec+usage.ru_stime.tv_usec)*1e-6;
                if(lastCpu>=0&&cpu>lastCpu)c.serviceCpu=100*(cpu-lastCpu)/(now-lastMeasure);
                lastCpu=cpu;
            }else lastCpu=-1;
            lastMeasure=now;
        }
        if(fd<0&&now>=nextBridge){
            fd=openBridge();c.bridge=fd>=0;nextBridge=now+2;
        }
        if(source.port&&now-source.seen>2)source.disconnect(c);
        if(source.sampled>=0&&now-source.sampled>2)source.expire(c);
        // A menü és az aktuális jelenet nem hálózati állapot.
        static bool announcedReady=false;
        if(c.appState==2){
            errno=0;
            bundle.tick(c);
            if(c.appState<0)c.installErr=errno;
            if(c.appState==1)c.registration=listApp(c.installErr);
        }
        if(c.bridge&&c.appState!=2&&!announcedReady){
            announcedReady=true;
            if(c.appState<0)notify("RKFG Test · Install failed. Check the dashboard.");
            else if(c.registration<0)notify("RKFG Test · Files ready. Check ShadowMountPlus.");
            else if(c.registration>0)notify("RKFG Test · Listed in ShadowMountPlus");
            else if(!c.online)notify("RKFG · Waiting for an application");
        }
        hints.poll(c,now);display.tick(c,now);
        web.tick(c,now);
        store.tick(c,now,c.stop);
        if(c.stop&&web.idle())break;
        if(fd<0){usleep(20000);continue;}
        pollfd p{fd,POLLIN,0};
        int ready=poll(&p,1,source.port?8:20);
        if(ready>0&&(p.revents&POLLIN))source.receive(fd,c,seconds(),web.port());
        else if((ready<0&&errno!=EINTR)||(p.revents&(POLLERR|POLLNVAL|POLLHUP))){
            close(fd);fd=-1;c.bridge=false;nextBridge=seconds()+2;
            if(source.port)source.disconnect(c);
        }
    }
    if(fd>=0)close(fd);
    return 0;
}
