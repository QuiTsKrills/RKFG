// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
#include <cmath>
#include <algorithm>
#include <cstdint>
namespace rkfg {
enum class Mode{off,fixed,adaptive};
inline const char* name(Mode m){return m==Mode::off?"off":m==Mode::fixed?"fixed":"adaptive";}
// Ha az óra alvás közben is a faliórával halad, ne mutassunk hamis 100%-ot.
inline bool idleClockOK(double start,double end,double elapsed){
    return start>=0 && end>=start && elapsed>=.010 && end-start<elapsed*.75;
}
// Overlay readings, one bit each. The order is part of the saved profile.
enum OvlItem{ovlFps,ovlMs,ovlMix,ovlLow,ovlCpu,ovlCpuTemp,ovlCpuClock,ovlGpuTemp,ovlGpuClock,ovlRam,ovlVram,ovlFan,ovlPower,ovlSsd,ovlCount};
constexpr int ovlAll=(1<<ovlCount)-1,ovlBasic=1<<ovlFps|1<<ovlMs,ovlUsual=ovlAll&~(1<<ovlCpuClock); // the CPU clock never moves on a console
struct Control{
    double displayFps=-1;int ovlRequest=-1,ovlState=0; // ovlState: 0 waiting, 1 on, -1 failed, -2 disabled, -3 game not responding
    bool otherOverlay=false,ovlOn=false;
    std::string sys; // console readings as JSON members
    double sysUntil=0; // the panel asked for them recently
    int ovlCorner=1,ovlSize=0,ovlItems=ovlUsual; // corner: top left, top right, bottom left, bottom right
    double displayMs=-1,displayLow=-1; // frame time and 1% low of a game without RKFG support
    // Frame generation in games (framegen.hpp). fgState: 0 off, 1 on its way or paused, 2 generating, -1 a problem
    int fgState=0,fgReal=0,fgGen=0;double fgTemp=-1;std::string fgText;
    std::string appTitle;int gamePid=0; // the running game, 0 for none
    int saved=0,appState=0;
    bool menu=false;
    bool direct=false;
    int speed=100,path=0;
    bool online=false,stop=false;int aq=0,applied=0;
    int cpuSource=0; // 0: nincs mérés, 1: folyamat, 2: főszál
    double cpuMs=-1,paceMs=-1;
    // Abszolút határidő: a renderelés idejét nem adjuk hozzá a képközhöz.
    // Az ébresztés és a parancspuffer előkészítése kap 0,45 ms előnyt.
    unsigned sleepUs(double now)const{
        if(!frames||oldRate!=rate()||oldBase!=base)return 0;
        double remain=due-now-.00045;
        if(remain<=0)return 0;
        return unsigned(std::min(remain,1./rate())*1000000.);
    }
    Mode mode=Mode::off;
    int upscale=0,dynamic=0,low=0,force120=0;
    bool amdError=false,lowActive=false;
    double waitMs=-1;
    double cpu=-1,gpu=-1,gpuMs=-1,ram=-1,peak=-1,lowFps=-1;
    double intervals[240]{},previous=-1;
    unsigned samples=0;
    void refreshLow(){
        const unsigned n=std::min(samples,240u);
        lowFps=-1;
        if(n<100)return;
        double sorted[240];std::copy_n(intervals,n,sorted);
        std::sort(sorted,sorted+n);
        double total=0;unsigned count=(n+99)/100;
        for(unsigned i=0;i<count;i++)total+=sorted[n-i-1];
        if(total>0)lowFps=count/total;
    }
    bool fsr=false,lsfg=false,ownLsfg=false,lsfgReady=false,lsfgFailed=false,available=false,failed=false; // ownLsfg: the user's file for it is there
    int generator()const{return lsfg?2:fsr;}
    void setGenerator(int n){fsr=n==1;lsfg=n==2;}
    int base=30,target=60,quality=0,work=540,automatic=720;
    int fps=0,realFps=0,genFps=0,outFps=0;
    uint64_t frames=0,generated=0,originals=0,shown=0,bytes=0;
    double ms=-1,due=0;
    int blur=0; // motion blur in games: off, low, medium, high
    int sharp=0,guard=50,cut=1; // cut: with any guard, also watches for scene cuts
    // Az új kimeneti képek közti időt mérjük, az ismétlések kimaradnak.
    // Az első két másodperc bemelegítés. A Welford-képlet nem tárol teljes naplót.
    int bench=0,left=0,benchFrames=0,gpuSamples=0;
    double begin=-1,last=-1,mean=0,m2=0,benchMs=0,benchFps=0,jitter=0,worst=0;
    void startTest(){
        bench=1;left=12;begin=last=-1;mean=m2=benchMs=benchFps=jitter=worst=0;
        benchFrames=gpuSamples=0;
    }
    void sample(double now,bool fresh){
        if(fresh){
            if(previous>=0&&now>previous)intervals[samples++%240]=now-previous;
            previous=now;
        }
        if(bench!=1)return;
        if(begin<0)begin=now;
        const double elapsed=now-begin;
        left=elapsed>=12?0:12-int(elapsed);
        if(elapsed<2)return;
        if(elapsed>=12){
            bench=2;benchFps=benchFrames/(elapsed-2);
            if(benchFrames>1)jitter=std::sqrt(std::max(0.,m2/(benchFrames-1)));
            return;
        }
        if(!fresh)return;
        if(last>=0){
            const double dt=(now-last)*1000,delta=dt-mean;
            mean+=delta/benchFrames;m2+=delta*(dt-mean);
            worst=std::max(worst,dt);
        }
        ++benchFrames;last=now;
    }
    void setGuard(int n){guard=n;cut=n>0;}
    // Fixed shows two to four pictures for each of the game's, saved as what that makes of 30 FPS; Adaptive as many as the target takes.
    int times()const{return target/30;}
    int rate()const{ // of the app's own scene; its FSR always doubles
        if(mode==Mode::off)return base;
        const int n=fsr?2:mode==Mode::fixed?times():std::max(1,target/base);
        return base*std::min(n,120/base);
    }
    bool neural()const{return rate()>base&&!fsr&&!lsfg&&available;}
    int desired()const{return quality?quality:automatic;}
    int slow=0,fast=0;
    void resetMeter(){ms=-1;slow=fast=0;}
    void measure(double value){
        if(value<=0||value>1000)return;
        if(bench==1&&left<=10&&begin>=0)benchMs+=(value-benchMs)/++gpuSamples;
        ms=ms<0?value:0.9*ms+0.1*value;
    }
    double settleUntil=0,retryAt=0;
    int blockedHeight=0;
    void autoStart(){
        automatic=work==540||work==720||work==900||work==1080?work:720;
        settleUntil=retryAt=0;blockedHeight=0;resetMeter();
    }
    // One sample per second. Ignore the first window after reallocating.
    void tuneProcessing(double now){
        if(menu||quality||!neural()||failed||outFps<=0||automatic!=work||now<settleUntil){
            slow=fast=0;return;
        }
        slow=outFps<.97*rate()?slow+1:0;
        fast=outFps>=.99*rate() && ms<900.0/rate()?fast+1:0;
        if(slow>=2&&work>540){
            blockedHeight=work;retryAt=now+20;
            automatic=work>900?900:work>720?720:540;
        }else if(fast>=3&&work<1080){
            int next=work<720?720:work<900?900:1080;
            if(next>=blockedHeight&&now<retryAt)return;
            automatic=next;
        }else return;
        settleUntil=now+1.6;slow=fast=0;
    }
    // Az időpontot egész maradékkal vezetjük. 40 -> 60 esetén
    // A, A-B 2/3, B-C 1/3, C következik. B-t egyszer rajzoljuk meg.
    int phase=0,oldRate=0,oldBase=0;
    unsigned index=0,sceneTime=0;
    bool ahead=false,lastFG=false;
    struct Plan {bool draw=false;unsigned slot=0;float t=0;bool fresh=false;};
    Plan next(double now){
        ++frames;
        Plan p;
        if(frames==1||oldRate!=rate()||oldBase!=base){
            samples=0;previous=-1;oldRate=rate();oldBase=base;due=now;phase=0;
            ahead=false;lastFG=false;
            if(frames>1)sceneTime+=120/base;
            p.draw=true;
        }
        if(now+.001<due)return p;
        if(now-due>=1.0/rate())due=now;
        due+=1.0/rate();
        ++shown;p.fresh=true;
        if(phase>=rate()){
            phase-=rate();index^=1;
            if(!ahead){sceneTime+=120/base;p.draw=true;}
            ahead=false;
        }
        p.slot=index;
        if(phase){
            if(!ahead){
                sceneTime+=120/base;
                p.draw=true;p.slot=1-index;ahead=true;
            }
            p.t=float(phase)/float(rate());++generated;
        }
        lastFG=phase!=0;
        if(p.draw)++originals;
        phase+=base;
        return p;
    }
};
class Web {
    int listenFd=-1,client=-1;
    double deadline=0,tickTime=0;
    int portNumber=0,code=0;
    const char* stage="init";
    bool usePoll=false;
    std::string input,output;
    size_t sent=0;
    void drop();
    std::string reply(const Control& current,Control& change);
public:
    Web()=default;
    Web(const Web&)=delete;
    Web& operator=(const Web&)=delete;
    ~Web();
    bool start(bool local=false);
    bool idle()const{return client<0;}
    bool active()const{return listenFd>=0;}
    int port()const{return portNumber;}
    int error()const{return code;}
    const char* status()const{return stage;}
    void tick(Control& state,double now);
};
}
