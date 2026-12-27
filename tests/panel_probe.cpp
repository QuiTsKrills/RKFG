// Csak a helyi böngészőteszt szimulált számlálói és a Vulkan-próba valódi képei.
#include "rkfg_web.hpp"
#include <chrono>
#include <cstdio>
#include <thread>
#include <fstream>
int main(){
    rkfg::Control c;rkfg::Web web;
    c.direct=c.available=c.online=c.readbackOK=c.bridge=true;
    c.fps=c.outFps=c.realFps=30;c.cpu=29;c.cpuSource=1;c.gpuMs=6;
    if(!web.start(true))return 1;
    printf("%d\n",web.port());fflush(stdout);
    while(true){
        double now=std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        if(now<c.watchUntil&&now-c.previewTime>.5){
            std::ifstream f("/tmp/frame"+std::to_string(c.previewId%2)+".rgb",std::ios::binary);
            c.preview.resize(62208);if(!f.read(c.preview.data(),62208))return 2;
            ++c.previewId;c.previewTime=now;
        }
        web.tick(c,now);std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}
