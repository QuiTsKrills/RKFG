// The app's real link: takes the controller's settings, then switches the overlay off.
#include "identity.hpp"
#include "game.hpp"
#include <cstdio>
#include <time.h>
using namespace rkfg;
int main(){
    Control c;c.appTitle="PPSA99317";c.available=true;GameLink link;
    auto now=[]{timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;};
    auto run=[&](int n){for(int i=0;i<n;i++){link.frame(c,now(),i&1);usleep(8000);}};
    run(60);printf("%d %d ",link.connected,c.ovlOn);
    c.ovlOn=false;run(60);printf("%d ",c.ovlOn);
    c.failed=true;run(30);printf("%d\n",c.failed); // replies must not re-apply an unchanged profile
}
