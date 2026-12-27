#include "game.hpp"
#include <cassert>
#include <chrono>
#include <thread>
#include <cstdio>
// Külön folyamat, képszámítás helyett ismert időzítésű tesztadatokkal.
int main(int argc,char** argv){
    rkfg::Control c;rkfg::GameLink link;
    for(int i=0;i<180;i++){
        if(i==32){assert(argc==2&&link.webPort==unsigned(std::atoi(argv[1])));assert(link.connected&&c.base==30&&c.mode==rkfg::Mode::fixed);c.guard=74;}
        if(i==140)assert(c.sharp==38&&c.guard==74);
        link.frame(c,1+i/60.,i%2,(i/10)%2==1);
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
}
