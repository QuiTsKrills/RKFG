// SPDX-License-Identifier: GPL-3.0-or-later
// Frame generation in games: starts the engine (engine/), passes the Frame Gen and Upscaler settings on and reads how it is.
// The engine is a program of its own, one per run of the game, so a fault in it does not take RKFG or the overlay down.
#pragma once
#include "store.hpp"
#include <arpa/inet.h>
#include <atomic>
#include <cmath>
#include <csignal>
#include <cstdarg>
#include <cstdlib>
#include <ctime>
#include <dirent.h>
#include <netinet/in.h>
#include <pthread.h>
#include <string>
#include <sys/socket.h>
#ifdef VK_EXAMPLE_PS5
#include "external/miniz/miniz.h"
#include "out/engine/engine.inc"
extern "C" const unsigned char rkfgEngine[],rkfgEngineEnd[];
#define FGDIR "/data/rkfg/fg"
#define LSFGDIR "/data/rkfg/lsfg" // the user's own lsfg4.bin
#define RKDISABLE "/data/rkfg/disable"
#else
#define FGDIR RKDIR "/fg"
#define LSFGDIR RKDIR "/lsfg"
#define RKDISABLE RKDIR "/disable"
static constexpr char engineId[]="test";
#endif
namespace rkfg {
#ifndef FG_PORT
#define FG_PORT 9021 // the payload loader's
#endif
class FrameGen{
    enum Phase{none,waiting,starting,loading,running,home,paused,failed,late,closed,fast}; // as in engine/src/engine.h
    static constexpr double hotAt=88,coolAt=80;
    static inline std::atomic<int> sending{0}; // 1 on its way, 2 sent, -1 no loader
    double next=0,sent=-100,live=-1;
    int early=0,size=0; // size: percent the running game started with
    bool quick=false; // and whether it may run at 40 FPS, for 120
    double shown=0; // different frames a second, by the engine
    bool hot=false,tripped=false,wasOn=false;
    std::string wrote;
    static std::string read(const char* p){
        char b[512];FILE* f=fopen(p,"rb");if(!f)return {};
        size_t n=fread(b,1,sizeof b,f);fclose(f);return std::string(b,n);
    }
    static void log(const char* fmt,...){
        FILE* f=fopen(FGDIR "/engine.log","a");if(!f)return;
        fputs("    RKFG ",f);va_list a;va_start(a,fmt);vfprintf(f,fmt,a);va_end(a);fputc('\n',f);fclose(f);
    }
    static void* send(void*){
        std::string e;
#ifdef VK_EXAMPLE_PS5
        e.resize(engineSize);mz_ulong n=engineSize;
        if(mz_uncompress(reinterpret_cast<unsigned char*>(&e[0]),&n,rkfgEngine,mz_ulong(rkfgEngineEnd-rkfgEngine))!=MZ_OK||n!=engineSize){sending=-1;return nullptr;}
#else
        e="engine";
#endif
        int s=socket(AF_INET,SOCK_STREAM,0);
        sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(FG_PORT);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
#ifdef VK_EXAMPLE_PS5
        a.sin_len=sizeof a;
#endif
        bool ok=s>=0&&!connect(s,reinterpret_cast<sockaddr*>(&a),sizeof a);
        for(size_t at=0;ok&&at<e.size();){
            const ssize_t n=::write(s,e.data()+at,std::min<size_t>(65536,e.size()-at));
            if(n<=0)ok=false;else at+=size_t(n);
        }
        if(s>=0)close(s);
        if(!ok)log("the engine was not sent: no payload loader");
        sending=ok?2:-1;return nullptr;
    }
    static bool wanted(const Control& c){return c.mode!=Mode::off;}
    // The game's render size. The network's buffers end at 60%, and below 50% the game's own upscaler has too little left.
    static int percent(const Control& c){return !c.quality?55:c.quality>1080?60:50;}
    // Subtitles always, never around the car. Guard adds screen edges, moving text and the check of the whole picture;
    // anti-ghosting that check alone.
    static int fixes(const Control& c){
        const bool guard=c.guard>=50;
        return 17|(guard?6:0)|(guard||c.cut?0:32);
    }
    static int target(const Control& c){return c.mode==Mode::adaptive?c.target:60;}
    // on, render size in percent, picture fixes, frames in the queue, FPS wanted, generator, 1 = 120 Hz output + 2 = adaptive, engine
    void tell(const Control& c,bool on){
        const std::string s=std::to_string(int(on))+" "+std::to_string(percent(c))+" "+std::to_string(fixes(c))+" "+(c.low?"2 ":"3 ")+std::to_string(target(c))+" "+std::to_string(c.generator())+" "+std::to_string(c.force120|(c.mode==Mode::adaptive)<<1)+" "+engineId+"\n";
        if(s==wrote)return;
        FILE* f=fopen(FGDIR "/switch.new","wb");if(!f)return;
        bool ok=fwrite(s.data(),1,s.size(),f)==s.size();ok=fclose(f)==0&&ok;
        if(ok&&!rename(FGDIR "/switch.new",FGDIR "/switch"))wrote=s;
    }
    static void clear(const std::string& dir,bool all){
        DIR* d=opendir(dir.c_str());if(!d)return;
        while(const dirent* e=readdir(d)){
            const std::string n=e->d_name,p=dir+"/"+n;
            if(n=="."||n==".."||(!all&&(n=="switch"||n=="state"||n.rfind("engine.",0)==0||n.rfind("textures-",0)==0)))continue;
            if(unlink(p.c_str())&&!all){clear(p,true);rmdir(p.c_str());}
        }
        closedir(d);
    }
public:
    void load(Control& c){
        mkdir(RKDIR,0755);
#ifdef VK_EXAMPLE_PS5
        mkdir("/data/rkfg",0777);
#endif
        mkdir(FGDIR,0777);mkdir(LSFGDIR,0777);clear(FGDIR,false); // files of 0.4.0
        wasOn=wanted(c);
    }
    void tick(Control& c,double now){
        const bool on=wanted(c);
        if(on!=wasOn){if(on){tripped=false;early=0;sent=-100;sending=0;}wasOn=on;next=0;}
        if(now<next)return;
        next=now+.5;
        c.ownLsfg=access(LSFGDIR "/lsfg4.bin",R_OK)==0;
        const bool disabled=access(RKDISABLE,F_OK)==0;
        if(c.fgTemp>=hotAt&&!hot){hot=true;log("too hot: %.0f C",c.fgTemp);}
        else if(hot&&c.fgTemp>=0&&c.fgTemp<=coolAt){hot=false;log("cool again: %.0f C",c.fgTemp);}
        // What it last said
        int pid=0,p=none,user=1,lowest=30,at=0;long t=0;unsigned real=0,added=0;
        const auto s=read(FGDIR "/state");
        if(sscanf(s.c_str(),"%d %ld %d %u %u %d %d %n",&pid,&t,&p,&real,&added,&user,&lowest,&at)<7)p=none;
        std::string why=at&&size_t(at)<s.size()?s.substr(at,s.find('\n',at)-at):"";
        for(char& ch:why)if(ch=='"'||ch=='\\'||ch<' ')ch=' ';
        // Its process is what counts: the file only gets old while the console sleeps.
        const bool alive=p!=none&&p!=closed&&pid>1&&(!kill(pid,0)||errno==EPERM)&&std::labs(long(time(nullptr))-t)<60;
        if(!alive&&p!=closed)p=none;
        // Two starts in a row that end within a minute are a pattern, not chance.
        if((p>=loading&&p<=paused)||p==fast){if(live<0)live=now;}
        else if(live>=0){
            early=now-live<60&&p!=failed?early+1:0;live=-1;
            if(early>=2){tripped=true;log("turned off: the game closed twice within a minute");}
        }
        if(p==starting||(p>=loading&&p<=paused&&!size)){size=percent(c);quick=target(c)>=105;}else if(p<starting||(p>paused&&p!=fast))size=0;
        c.fgFloor=alive&&(p>=loading&&p<=paused||p==fast)&&lowest==60?60:30;
        const bool go=on&&!disabled&&!tripped;
        tell(c,go&&!(hot&&p>=loading)); // heat only pauses what runs; it never keeps the next start out
        if(go&&!alive&&sending!=1&&(p==closed||now-sent>20)&&now-sent>2){
            sent=now;sending=1;unlink(FGDIR "/state");
            pthread_t th;if(pthread_create(&th,nullptr,send,nullptr)==0)pthread_detach(th);else sending=-1;
        }
        // For the page and the overlay
        const char* text="";
        c.fgReal=c.fgGen=0;c.fgState=go?1:0;
        shown=p>=running&&p<=paused&&real?(real+added)/10.:0;
        const auto bad=[&](const char* what){c.fgState=-1;text=what;};
        if(!on)text="";
        else if(disabled)bad("Disabled");
        else if(c.lsfg&&!c.ownLsfg)bad("LSFG file missing");
        else if(tripped)bad("Stopped: the game crashed twice");
        else if(!alive){if(sending==-1)bad("Payload loader not running");else text="Starting";}
        else switch(p){
            case waiting:text="Ready";break;
            case starting:text="Loading";break;
            case loading:if(why.empty())text="Loading";else bad(why.c_str());break;
            case running:c.fgState=2;c.fgReal=int(real/10.+.5);c.fgGen=int(added/10.+.5);
                text=!c.appTitle.empty()&&c.appTitle!="PPSA38500"?why.empty()?"On":why.c_str():size!=percent(c)?"On, restart the game for the new resolution":target(c)>=105&&!quick?"On, restart the game for 120":"On";break;
            case home:text="Paused";break;
            case fast:text=c.force120||target(c)>60?"The screen stays at 60 Hz":"60 FPS game: turn on Force 120 Hz";break;
            case paused:text=hot?"Paused: too hot":user?"On":"Off in game";break;
            case late:text="Restart the game";break;
            case failed:bad(why.empty()?"Restart the game":why.c_str());break;
            default:text="Starting";
        }
        c.fgText=text;
    }
    // The display counts a frame that is shown twice as two: without added frames, and between the even goals.
    void correct(Control& c)const{
        if(shown<=0||c.displayFps<shown+3)return;
        c.displayFps=std::round(shown);c.displayMs=1000/shown;c.displayLow=-1;
    }
    void quit(Control& c){tell(c,false);} // a waiting engine leaves, one in a game pauses until the game closes
};
}
