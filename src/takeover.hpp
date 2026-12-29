// SPDX-License-Identifier: GPL-3.0-or-later
// One controller at a time. Loading a new version stops the running one.
#pragma once
#include "store.hpp"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <string>
#include <sys/file.h>
#include <sys/socket.h>
namespace rkfg {
inline std::string askLocal(int port,const char* request){
    int s=socket(AF_INET,SOCK_STREAM,0);if(s<0)return {};
    struct Guard{int s;~Guard(){close(s);}} guard{s};
    fcntl(s,F_SETFL,O_NONBLOCK);
    sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(uint16_t(port));a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
#ifdef VK_EXAMPLE_PS5
    a.sin_len=sizeof a;
#endif
    auto ready=[&](short ev){pollfd p{s,ev,0};return poll(&p,1,400)>0&&(p.revents&ev);};
    if(connect(s,(sockaddr*)&a,sizeof a)<0&&errno!=EINPROGRESS)return {};
    if(!ready(POLLOUT))return {};
    const std::string all=std::string(request)+" HTTP/1.1\r\nHost: 127.0.0.1\r\nX-RKFG: panel\r\nConnection: close\r\n\r\n";
    if(send(s,all.data(),all.size(),MSG_NOSIGNAL)!=ssize_t(all.size()))return {};
    std::string reply;char b[2048];
    while(reply.size()<16384&&ready(POLLIN)){auto n=recv(s,b,sizeof b,0);if(n<=0)break;reply.append(b,size_t(n));}
    return reply;
}
inline int tryLock(){
    int fd=open(RKDIR "/controller.lock",O_CREAT|O_RDWR|O_NOFOLLOW|O_CLOEXEC,0600);
    if(fd<0)return -2; // no lock file possible: carry on as before
    if(flock(fd,LOCK_EX|LOCK_NB)==0)return fd;
    const bool busy=errno==EWOULDBLOCK;close(fd);return busy?-1:-2;
}
// The lock, 0 when locking is unavailable, or -1 when another copy will not stop.
inline int takeOver(){
    bool asked=false;
    for(int port=8765;port<=8774;++port){
        const auto s=askLocal(port,"GET /status");
        // Versions before 0.3.9 have no lock, so ask by address. RKFG Test's own page is "direct".
        if(s.find("\"ovlState\":")!=std::string::npos&&s.find("\"direct\":0")!=std::string::npos){
            askLocal(port,"POST /stop");asked=true;
        }
    }
    if(asked)usleep(1500000);
    for(int i=0;i<40;++i){
        const int fd=tryLock();
        if(fd>=0)return fd;
        if(fd==-2)return 0;
        usleep(250000);
    }
    return -1;
}
}
