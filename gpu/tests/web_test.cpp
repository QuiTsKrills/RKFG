// Csak a PC-s HTTP-próba, a kijelzett számlálók szimuláltak.
#include "../ps5/src/rkfg_web.hpp"
#include <chrono>
#include <thread>
#include <iostream>
int main(){
    rkfg::Web web;
    rkfg::Control control;
    control.direct=control.online=control.bridge=control.available=true;
    if(!web.start(true))return 3;
    std::cout<<"RKFG PC-s próba, http://127.0.0.1:"<<web.port()<<"/"<<std::endl;
    using Clock=std::chrono::steady_clock;
    auto next=Clock::now();
    for(;;){
        web.tick(control,std::chrono::duration<double>(Clock::now().time_since_epoch()).count());
        auto plan=control.next(std::chrono::duration<double>(Clock::now().time_since_epoch()).count());
        control.sample(std::chrono::duration<double>(Clock::now().time_since_epoch()).count(),plan.fresh);
        next+=std::chrono::microseconds(8333);
        std::this_thread::sleep_until(next);
    }
}
