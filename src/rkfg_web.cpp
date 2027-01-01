// RKFG 0.3.1 · GPL-3.0-or-later
#include "rkfg_web.hpp"
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <cerrno>
#include <cstring>
#include <algorithm>
namespace rkfg {
static constexpr char panel[]=
#include "panel.inc"
;
static bool nonblocking(int fd){
    int flags=fcntl(fd,F_GETFL,0);
    return flags>=0&&fcntl(fd,F_SETFL,flags|O_NONBLOCK)==0;
}
static bool privateIP(uint32_t net){
    auto ip=ntohl(net);
    return (ip>>24)==127||(ip>>24)==10||(ip>>20)==0xac1||(ip>>16)==0xc0a8;
}
void Web::drop(){
    if(client>=0)close(client);
    client=-1;input.clear();output.clear();sent=0;
}
Web::~Web(){drop();if(listenFd>=0)close(listenFd);}
bool Web::start(bool local){
    if(active())return true;
    portNumber=0;code=0;stage="init";
    // Foglalt port esetén a következőre lépünk. A kiválasztott szám a tévén látható.
    for(int port=8765;port<=8774;++port){
        portNumber=port;
        int fd=socket(AF_INET,SOCK_STREAM,0);
        if(fd<0){stage="socket";code=errno;return false;}
        int yes=1;
        setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&yes,sizeof(yes));
        sockaddr_in a{};
#if defined(__FreeBSD__) || defined(__PROSPERO__) || defined(VK_EXAMPLE_PS5)
        a.sin_len=sizeof(a);
#endif
        a.sin_family=AF_INET;a.sin_port=htons(port);
        a.sin_addr.s_addr=htonl(local?INADDR_LOOPBACK:INADDR_ANY);
        if(bind(fd,reinterpret_cast<sockaddr*>(&a),sizeof(a))<0)stage="bind";
        else if(listen(fd,2)<0)stage="listen";
        else{
            // Ha a rendszer nem engedi az F_SETFL-t, nulla várakozással
            // vizsgáljuk a figyelő socketet. Kizárólag ez a szál fogad klienst.
            usePoll=!nonblocking(fd);
            if(usePoll){
                pollfd probe{fd,POLLIN,0};
                if(poll(&probe,1,0)<0){code=errno;stage="poll";close(fd);return false;}
            }
            listenFd=fd;stage=usePoll?"poll":"ready";code=0;return true;
        }
        code=errno;close(fd);
        if(code!=EADDRINUSE)return false;
    }
    return false;
}
static std::string response(const char* code,const std::string& body,bool html=false){
    return std::string("HTTP/1.1 ")+code+"\r\nConnection: close\r\nCache-Control: no-store\r\n"
       "X-Content-Type-Options: nosniff\r\nContent-Security-Policy: default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'\r\n"
       "Content-Type: "+(html?"text/html":"application/json")+"; charset=utf-8\r\nContent-Length: "+
       std::to_string(body.size())+"\r\n\r\n"+body;
}
std::string Web::reply(const Control& s,Control& change){
    const auto request=input.substr(0,input.find("\r\n"));
    if(request=="GET / HTTP/1.1")return response("200 OK",panel,true);
    // Csak a saját panel küld egyedi fejlécet. Nincs CORS, fájlolvasás vagy általános parancs.
    bool ok=false;
    for(size_t pos=request.size()+2;pos<input.size();){
        auto end=input.find("\r\n",pos);
        if(end==pos||end==std::string::npos)break;
        std::string line=input.substr(pos,end-pos);
        for(auto& c:line)if(c>='A'&&c<='Z')c=char(c+32);
        if(line=="x-rkfg: panel")ok=true;
        if(line.rfind("host:",0)==0&&line!="host: localhost"&&line.find_first_not_of("0123456789.: ",5)!=std::string::npos)
            return response("403 Forbidden","{}");
        if(line.rfind("sec-fetch-site:",0)==0&&line!="sec-fetch-site: same-origin"&&line!="sec-fetch-site: none")
            return response("403 Forbidden","{}");
        pos=end+2;
    }
    if(!ok)return response("403 Forbidden","{}");
    change.sysUntil=tickTime+5;
    // Az engedélyezett parancsok zárt listája. A panel privát LAN-on érhető el.
    const auto old=s.mode;const int base=s.base,goal=s.target;const int generator=s.generator();
    auto number=[&](const std::string& field){
        const std::string prefix="POST /"+field+"/";
        if(request.rfind(prefix,0)!=0)return -1;
        auto val=request.substr(prefix.size(),request.find(' ',prefix.size())-prefix.size());
        if(val.empty()||val.size()>3||request!=prefix+val+" HTTP/1.1")return -1;
        int n=0;
        for(char d:val){if(d<'0'||d>'9')return -1;n=n*10+d-'0';}
        return n;
    };
    if(request=="POST /stop HTTP/1.1"&&!s.direct)change.stop=true;
    else if(s.bench==1&&request!="GET /status HTTP/1.1")return response("409 Conflict","{}");
    else if(int n=number("sharp");n>=0&&n<=100)change.sharp=n;
    else if(int n=number("guard");n>=0&&n<=100)change.setGuard(n);
    else if(int n=number("upscale");n>=0&&n<=3){change.upscale=n;change.aq=0;change.amdError=false;}
    else if(int n=number("aq");n==0||n==1){change.aq=n;if(n&&!s.upscale)change.upscale=1;}
    else if(int n=number("dynamic");n==0||n==1)change.dynamic=n;
    else if(int n=number("low");n==0||n==1)change.low=n;
    else if(int n=number("blur");n>=0&&n<=3)change.blur=n;
    else if(int n=number("force120");n==0||n==1)change.force120=n;
    else if(int n=number("ovlOn");(n==0||n==1))change.ovlRequest=n;
    else if(int n=number("ovlCorner");n>=0&&n<=3)change.ovlCorner=n;
    else if(int n=number("ovlSize");n>=0&&n<=2)change.ovlSize=n;
    else if(int n=number("ovlShow");n>=0&&n<ovlCount)change.ovlItems|=1<<n;
    else if(int n=number("ovlHide");n>=0&&n<ovlCount)change.ovlItems&=~(1<<n);
    else if(int n=number("ovlPreset");n==0||n==1)change.ovlItems=n?ovlAll:ovlBasic;
    else if(request=="POST /mode/off HTTP/1.1"||request=="POST /engine/off HTTP/1.1"){change.mode=Mode::off;change.setGenerator(0);}
    else if(request=="POST /mode/fixed HTTP/1.1"&&(s.available||s.generator()))change.mode=Mode::fixed;
    else if(request=="POST /mode/adaptive HTTP/1.1"&&(s.available||s.generator()))change.mode=Mode::adaptive;
    else if(request=="POST /engine/fsr HTTP/1.1"){change.setGenerator(1);if(old==Mode::off)change.mode=Mode::fixed;change.amdError=false;}
    else if(request=="POST /engine/neural HTTP/1.1"&&s.available){change.setGenerator(0);if(old==Mode::off)change.mode=Mode::fixed;}
    else if(request=="POST /engine/lsfg HTTP/1.1"&&s.ownLsfg){change.setGenerator(2);if(old==Mode::off)change.mode=Mode::fixed;}
    else if(int n=number("target");n==60||n==90||n==120)change.target=n;
    else if(request=="POST /quality/0 HTTP/1.1"){change.quality=0;change.autoStart();change.failed=false;}
    else if(request=="POST /quality/540 HTTP/1.1"){change.quality=540;change.failed=false;}
    else if(request=="POST /quality/720 HTTP/1.1"){change.quality=720;change.failed=false;}
    else if(request=="POST /quality/900 HTTP/1.1"){change.quality=900;change.failed=false;}
    else if(request=="POST /quality/1080 HTTP/1.1"){change.quality=1080;change.failed=false;}
    else if(request!="GET /status HTTP/1.1")return response("404 Not Found","{}");
    if(old!=s.mode||base!=s.base||goal!=s.target||generator!=s.generator())change.resetMeter();
    const std::pair<const char*,double> numbers[]={{"saved",s.saved},{"appState",s.appState},{"direct",s.direct},{"online",s.online},{"bench",s.bench},
        {"source",s.realFps},{"gen",s.genFps},{"out",s.outFps},{"lowFps",s.lowFps},{"displayFps",s.displayFps},{"displayMs",s.displayMs},{"displayLow",s.displayLow},
        {"otherOverlay",s.otherOverlay},{"ovlOn",s.ovlOn},{"ovlState",s.ovlState},{"ovlCorner",s.ovlCorner},{"ovlSize",s.ovlSize},{"ovlItems",s.ovlItems},
        {"fgState",s.fgState},{"fgReal",s.fgReal},{"fgGen",s.fgGen},{"ownLsfg",s.ownLsfg},{"available",s.available},{"target",s.target},{"low",s.low},{"force120",s.force120},
        {"guard",s.guard},{"quality",s.quality},{"blur",s.blur},{"upscale",s.upscale},{"aq",s.aq},{"sharp",s.sharp},{"dynamic",s.dynamic}};
    std::string body=std::string(R"({"mode":")")+name(s.mode)+R"(","engine":")"+(s.mode==Mode::off?"off":s.lsfg?"lsfg":s.fsr?"fsr":"neural")+
        R"(","appTitle":")"+s.appTitle+R"(","fgText":")"+s.fgText+R"(","sys":{)"+s.sys+"}";
    for(const auto& [key,value]:numbers){char b[64];snprintf(b,sizeof b,",\"%s\":%.9g",key,value);body+=b;}
    return response("200 OK",body+"}");
}
// Képenként egy rövid, nem blokkoló lépés. Egy lassú böngésző nem fogja meg a renderelést.
void Web::tick(Control& s,double now){
    tickTime=now;
    if(!active())return;
    if(client<0){
        if(usePoll){
            pollfd probe{listenFd,POLLIN,0};
            int ready=poll(&probe,1,0);
            if(ready<0&&errno==EINTR)return;
            if(ready<0||(probe.revents&(POLLERR|POLLNVAL|POLLHUP))){
                code=ready<0?errno:EIO;stage="poll";close(listenFd);listenFd=-1;return;
            }
            if(!(probe.revents&POLLIN))return;
        }
        sockaddr_in remote{};socklen_t n=sizeof(remote);
        client=accept(listenFd,reinterpret_cast<sockaddr*>(&remote),&n);
        if(client<0){
            if(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR||errno==ECONNABORTED)return;
            code=errno;stage="accept";close(listenFd);listenFd=-1;return;
        }
        if(!privateIP(remote.sin_addr.s_addr)){drop();return;}
        deadline=now+2.0;
    }
    if(now>deadline){drop();return;}
    if(output.empty()){
        char data[2048];
        auto n=recv(client,data,sizeof(data),MSG_DONTWAIT);
        if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR))return;
        if(n<=0||input.size()+size_t(n)>8192){drop();return;}
        input.append(data,size_t(n));
        if(input.find("\r\n\r\n")==std::string::npos)return;
        output=reply(s,s);
    }
    auto n=send(client,output.data()+sent,output.size()-sent,MSG_NOSIGNAL|MSG_DONTWAIT);
    if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR))return;
    if(n<=0){drop();return;}
    sent+=size_t(n);
    if(sent==output.size())drop();
}
}
