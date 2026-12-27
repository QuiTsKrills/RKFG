// Valós Linux-időzítés, GPU és kijelző nélkül. A szimulált munka 1 ms.
#include "../ps5/src/rkfg_web.hpp"
#include <chrono>
#include <thread>
#include <cstdio>
int main(){
    using namespace std::chrono;
    for(int fps:{30,40,60,80,90,120}){
        rkfg::Control c;
        c.base=fps<=60?fps:fps/2;
        c.mode=fps<=60?rkfg::Mode::off:rkfg::Mode::fixed;
        if(fps==90){c.mode=rkfg::Mode::adaptive;c.base=30;c.target=90;}
        auto start=steady_clock::now();
        auto now=[&]{return duration<double>(steady_clock::now()-start).count();};
        double slept=0;
        for(int i=0;i<2*fps;++i){
            auto t=now();
            if(unsigned us=c.sleepUs(t))std::this_thread::sleep_for(microseconds(us));
            slept+=now()-t;
            c.next(now());
            std::this_thread::sleep_for(milliseconds(1));
        }
        printf("%d fps | %llu/%llu fresh | %.2f ms sleep/frame | %.2f fps\n",fps,
            (unsigned long long)c.shown,(unsigned long long)c.frames,slept*1000/c.frames,(c.frames-1)/(now()-.001));
    }
}
