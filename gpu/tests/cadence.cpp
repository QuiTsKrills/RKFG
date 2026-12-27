#include "../ps5/src/rkfg_web.hpp"
#include <cassert>
#include <cstdio>
#include <cmath>
#include <numeric>
using namespace rkfg;
int main(){
    for(int base:{30,40,60})for(Mode m:{Mode::off,Mode::fixed,Mode::adaptive})for(int target:{60,90,120}){
        if(m!=Mode::adaptive&&target!=60)continue;
        Control c;c.base=base;c.target=target;c.mode=m;c.available=true;
        const int rate=m==Mode::off?base:m==Mode::fixed?2*base:target;
        unsigned src[2]={},out=0;
        for(int i=0;i<1200;i++){
            auto p=c.next(200+i/120.0);
            if(p.draw)src[p.slot]=c.sceneTime;
            if(!p.fresh)continue;
            double pos=src[c.index];
            if(p.t>0){
                assert(src[1-c.index]>pos && p.t<1);
                pos+=p.t*(src[1-c.index]-pos);
            }
            assert(std::abs(pos-out*120.0/rate)<.001);
            ++out;
        }
        assert(out==10u*rate && c.shown==out && c.originals==10u*base+(rate>base?1:0));
        assert(c.generated==10u*(rate-std::gcd(base,rate)));
        printf("%d %s -> %d OK\n",base,name(m),rate);
    }
    // 10 s virtuális idő. A renderelési idő és az ébresztési késés változik.
    for(int base:{30,40,60})for(Mode mode:{Mode::off,Mode::fixed,Mode::adaptive})for(int goal:{60,90,120}){
        if(mode!=Mode::adaptive&&goal!=60)continue;
        Control paced;paced.base=base;paced.mode=mode;paced.target=goal;
        double now=100;
        int n=paced.rate()*10;
        for(int i=0;i<n;++i){
            unsigned wait=paced.sleepUs(now);
            if(i)assert(wait>0);
            now+=wait/1e6+(i%7)*.00014;
            auto p=paced.next(now);
            assert(p.fresh);
            assert(std::abs(now-100-double(i)/paced.rate())<.0005);
            now+=.0002+(i%6)*.001;
        }
        assert(paced.frames==unsigned(n)&&paced.frames==paced.shown);
        assert(!paced.sleepUs(now+5));
        assert(paced.next(now+5).fresh);
        assert(paced.sleepUs(now+5)>0);
        paced.base=base==30?60:30;
        assert(!paced.sleepUs(now+5));
    }
    assert(idleClockOK(1.,1.001,.024));
    assert(!idleClockOK(1.,1.024,.024));
    assert(!idleClockOK(-1.,-1.,.024));
    assert(!idleClockOK(1.,0.,.024));
    puts("Pacing and clock probes OK");
    Control c;c.mode=Mode::adaptive;c.target=120;c.available=true;
    c.work=720;c.outFps=120;c.bench=1;
    for(int i=0;i<3;i++)c.tuneProcessing(i);
    assert(c.desired()==900);c.work=900;
    for(int i=3;i<7;i++)c.tuneProcessing(i);
    assert(c.desired()==1080);c.work=1080;c.outFps=97;
    c.tuneProcessing(8);c.tuneProcessing(9);assert(c.desired()==900);
    c.work=900;c.outFps=120;
    for(int i=10;i<29;i++)c.tuneProcessing(i);
    assert(c.desired()==900);c.tuneProcessing(29);assert(c.desired()==1080);
    c.quality=1440;c.outFps=32;
    for(int i=30;i<40;i++)c.tuneProcessing(i);
    assert(c.desired()==1440);c.work=1440;c.quality=0;c.autoStart();
    assert(c.desired()==720);c.work=720;c.menu=true;
    c.tuneProcessing(40);c.tuneProcessing(41);assert(c.desired()==720);
    c.menu=false;c.tuneProcessing(42);c.tuneProcessing(43);assert(c.desired()==540);
    c.bench=0;
    c.quality=1080;assert(c.desired()==1080);
    c.next(0);c.next(.00833);c.mode=Mode::off;assert(c.next(.01666).draw && !c.lastFG);
    assert(c.next(90).fresh&&!c.next(90.0001).fresh);

    c.startTest();
    for(int i=0;i<=1440;i++){
        c.sample(200+i/120.0,i%2==0);
        if(i%4==0)c.measure(3.75);
    }
    c.refreshLow();assert(std::abs(c.lowFps-60)<.01);assert(c.bench==2 && c.gpuSamples==300 && c.benchFps==60);
    assert(c.jitter<.001 && std::abs(c.worst-1000./60)<.001);
    assert(std::abs(c.benchMs-3.75)<.001);
    c.startTest();c.sample(0,true);c.sample(2,true);c.sample(2.1,true);c.sample(2.14,true);c.sample(12,false);
    assert(c.bench==2 && c.jitter>29.9 && c.worst>99.9 && !c.gpuSamples);
    puts("Resolution and timing OK");
}
