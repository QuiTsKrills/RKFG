#include "session.hpp"
#include <cassert>
#include <chrono>
#include <thread>
#include <cstdio>
int main(){
    rkfg::Client client;
    for(int i=1;i<=30;++i){
        rkfg::Stats s;s.time=i/60.;s.source=1;
        if(client.update(s)){
            assert(client.settings.engine==1&&client.settings.scale==2&&client.settings.target==120);
            assert(client.settings.width()==1129&&client.settings.height()==635);
            puts("Client OK");return 0;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(12));
    }
    return 1;
}
