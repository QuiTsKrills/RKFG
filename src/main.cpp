// RKFG 0.8.9 • GPL-3.0-or-later. Nincs tesztjelenet, nincs saját VideoOut.
#include "rkfg_web.hpp"
#include "game.hpp"
#include "store.hpp"
#include "bundle.hpp"
#include "identity.hpp"
#include "display.hpp"
#include "overlay/include/overlay.hpp"
#include "registration.hpp"
#include <time.h>
#include <cstdio>
#include <poll.h>
#include <csignal>
#include "takeover.hpp"
#include "framegen.hpp"
using namespace rkfg;
static double seconds(){
    timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;
}
static bool valid(float v){return std::isfinite(v)&&v>=0&&v<1e6;}
static double metric(float v){return valid(v)?v:-1;}
struct Source{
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
        c.appTitle.clear();c.menu=false;*this=Source{};c.online=false;c.failed=c.amdError=c.lowActive=false;c.bytes=0;
        c.cpu=c.cpuMs=c.ram=c.peak=c.waitMs=c.lowFps=c.gpu=c.gpuMs=c.ms=c.paceMs=-1;
        c.outFps=c.realFps=c.genFps=c.cpuSource=c.applied=c.samples=0;c.previous=-1;
        if(c.bench==1)c.bench=0;
        c.resetMeter();
    }
    void receive(int fd,Control& c,double now,unsigned httpPort){
        GameFrame f{};const auto& s=f.stats;sockaddr_in addr{};socklen_t n=sizeof addr;
        if(recvfrom(fd,&f,sizeof f,MSG_DONTWAIT,(sockaddr*)&addr,&n)!=sizeof f||s.magic!=gameTag||!f.profile.valid())return;
        const std::string title(f.title,strnlen(f.title,sizeof f.title));
        if((!title.empty()&&!validTitle(title))||addr.sin_addr.s_addr!=htonl(INADDR_LOOPBACK)||
            !std::isfinite(s.time)||s.time<0||s.time>1e11||s.scale<0||s.scale>3||
            (s.work!=0&&s.work!=540&&s.work!=720&&s.work!=900&&s.work!=1080)||
            (port&&(port!=addr.sin_port||int32_t(s.seq-seq)<=0||s.time<=last)))return;
        bool first=!port;if(first){port=addr.sin_port;start=s.time;c.online=true;}
        c.appTitle=title;
        const bool menu=s.menu!=0;
        if(menu!=c.menu){
            c.menu=menu;start=s.time;count=real=gen=ngpu=0;gpu=0;first=true;
            c.realFps=c.genFps=c.outFps=c.samples=0;c.previous=-1;c.lowFps=-1;c.resetMeter();
            c.gpu=c.gpuMs=-1;busy=freeCount=0;
        }
        if(!first&&f.change>ack){f.profile.withSwitch(c).apply(c);ack=f.change;}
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
            c.refreshLow();adapt(c,s.time);count=gen=real=ngpu=0;gpu=0;start=s.time;
        }
        Reply r{};r.seq=seq;r.profile=Profile::get(c);r.profile.overlay&=1;r.ack=ack;r.watch=(c.bench==1?0x20000u:0)|(httpPort<<1);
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
// Says once that a game was opened. One that was there before RKFG is not news, nor is RKFG Test.
struct GameStart{
    int last=0;double first=-1;
    void tick(const Control& c,double now){
        if(first<0)first=now;
        if(c.online||c.gamePid==last||(c.gamePid&&c.appTitle.empty()))return;
        last=c.gamePid;
        if(last&&now-first>3&&c.appTitle!="PPSA99317")notify(("Game started "+c.appTitle).c_str());
    }
};
static int openBridge(){
    int fd=socket(AF_INET,SOCK_DGRAM,0);
    if(fd<0)return -1;
    auto a=localAddress();
    if(bind(fd,(sockaddr*)&a,sizeof a)==0)return fd;
    close(fd);return -1;
}
static volatile sig_atomic_t quitSignal=0;
int main(){
    signal(SIGPIPE,SIG_IGN);
    signal(SIGTERM,[](int){quitSignal=1;});signal(SIGINT,[](int){quitSignal=1;});
    mkdir(RKDIR,0755);
    const int lock=takeOver();
    if(lock<0){notify("RKFG is already running. Stop it on its web page first.");return 4;}
    Control c;c.available=true;
    overlay::init();
    Display display;TitleHints hints;GameStart started;Web web;Source source;Store store;store.load(c);FrameGen framegen;framegen.load(c);Bundle bundle;
#ifdef VK_EXAMPLE_PS5
    constexpr bool local=false;
#else
    constexpr bool local=true;
#endif
    // A telefonos felület önállóan is működik, a helyi adatport később is felállhat.
    int fd=-1,attempts=0;
    double nextBridge=0;
    bool announced=false;
    for(;;){
        if(!web.active()){
            if(!web.start(local)){
                if(++attempts==5){
                    char message[120];
                    snprintf(message,sizeof message,"RKFG web error (%s, %d)",web.status(),web.error());
                    notify(message);
                    if(fd>=0)close(fd);
                    overlay::quit();
                    return 3;
                }
                usleep(500000);
                continue;
            }
            attempts=0;
            if(!announced){
                char msg[128];snprintf(msg,sizeof msg,"RKFG started - Web %d",web.port());notify(msg);
                bundle.start(c);
                announced=true;
            }
#ifndef VK_EXAMPLE_PS5
            printf("RKFG 0.8.9 HTTP %d\n",web.port());fflush(stdout);
#endif
        }
        if(quitSignal)c.stop=true;
        double now=seconds();
        if(fd<0&&now>=nextBridge){
            fd=openBridge();nextBridge=now+2;
        }
        if(source.port&&now-source.seen>2)source.disconnect(c);
        // A menü és az aktuális jelenet nem hálózati állapot.
        if(c.appState==2){
            bundle.tick(c);
            if(c.appState==1)listApp();
        }
        hints.poll(c,now);started.tick(c,now);display.tick(c,now);framegen.correct(c);
        overlay::tick(c,now);
        web.tick(c,now);
        framegen.tick(c,now);
        store.tick(c,now,c.stop);
        if(c.stop){framegen.quit(c);overlay::quit();} // before leaving, so nothing stays on screen
        if(c.stop&&web.idle())break;
        // Short waits only while there is something to do.
        const int wait=c.appState==2?1:!web.idle()?2:source.port?8:33;
        if(fd<0){usleep(wait*1000);continue;}
        pollfd p{fd,POLLIN,0};
        int ready=poll(&p,1,wait);
        if(ready>0&&(p.revents&POLLIN))source.receive(fd,c,seconds(),web.port());
        else if((ready<0&&errno!=EINTR)||(p.revents&(POLLERR|POLLNVAL|POLLHUP))){
            close(fd);fd=-1;nextBridge=seconds()+2;
            if(source.port)source.disconnect(c);
        }
    }
    if(fd>=0)close(fd);
    return 0;
}
