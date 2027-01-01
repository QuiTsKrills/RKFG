// Stands in for an app: the overlay comes back as 0 or 1.
#include "identity.hpp"
#include "game.hpp"
#include <poll.h>
#include <cstdio>
using namespace rkfg;
int main(){
    int s=socket(AF_INET,SOCK_DGRAM,0);auto a=localAddress();
    if(connect(s,(sockaddr*)&a,sizeof a))return 1;
    GameFrame f{};memcpy(f.title,"PPSA99317",9);
    Control c;c.guard=42;f.profile=Profile::get(c);f.profile.overlay=1;
    Reply r{};
    for(int i=1;i<4;i++){
        f.stats.seq=i;f.stats.time=i*.1;f.change=i>1?1:0;
        if(send(s,&f,sizeof f,0)!=sizeof f)return 2;
        pollfd p{s,POLLIN,0};if(poll(&p,1,1000)<1||recv(s,&r,sizeof r,0)!=sizeof r)return 3;
    }
    printf("reply overlay=%d\n",r.profile.overlay);
}
