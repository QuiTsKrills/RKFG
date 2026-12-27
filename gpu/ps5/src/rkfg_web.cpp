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
       "X-Content-Type-Options: nosniff\r\nContent-Security-Policy: default-src 'none'; media-src blob:; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'\r\n"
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
        if(line.rfind("sec-fetch-site:",0)==0&&line!="sec-fetch-site: same-origin"&&line!="sec-fetch-site: none")
            return response("403 Forbidden","{}");
        pos=end+2;
    }
    if(!ok)return response("403 Forbidden","{}");
    if(request=="GET /preview HTTP/1.1"){
        change.watchUntil=tickTime+3;
        const bool ok=s.online&&!s.preview.empty()&&tickTime-s.previewTime<2;
        if(!ok)return "HTTP/1.1 204 No Content\r\nConnection: close\r\nCache-Control: no-store\r\n\r\n";
        return std::string("HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nCache-Control: no-store\r\nConnection: close\r\nX-Frame: ")+
            std::to_string(s.previewId)+"\r\nContent-Length: "+std::to_string(s.preview.size())+"\r\n\r\n"+s.preview;
    }
    // Az engedélyezett parancsok zárt listája. A panel privát LAN-on érhető el.
    const auto old=s.mode;const int base=s.base,goal=s.target;const bool fsr=s.fsr;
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
    else if(request=="POST /test/start HTTP/1.1"&&!s.online)return response("409 Conflict","{}");
    else if(request=="POST /test/start HTTP/1.1")change.startTest();
    else if(request=="POST /test/stop HTTP/1.1"){change.bench=0;change.left=0;}
    else if(s.bench==1&&request!="GET /status HTTP/1.1")return response("409 Conflict","{}");
    else if(int n=number("sharp");n>=0&&n<=100)change.sharp=n;
    else if(int n=number("guard");n>=0&&n<=100)change.guard=n;
    else if(int n=number("cut");n==0||n==1)change.cut=n;
    else if(int n=number("upscale");n>=0&&n<=3){change.upscale=n;change.aq=0;change.amdError=false;}
    else if(int n=number("aq");n==0||n==1){change.aq=n;if(n&&!s.upscale)change.upscale=1;}
    else if(int n=number("dynamic");n==0||n==1)change.dynamic=n;
    else if(int n=number("low");n==0||n==1)change.low=n;
    else if(int n=number("prefEnabled");(n==0||n==1)&&!s.direct){change.prefRequest=n;change.prefResult=0;}
    else if(int n=number("mini");n==0||n==1)change.mini=n;
    else if(request=="POST /mode/off HTTP/1.1"||request=="POST /engine/off HTTP/1.1"){change.mode=Mode::off;change.fsr=false;}
    else if(request=="POST /mode/fixed HTTP/1.1"&&(s.available||s.fsr))change.mode=Mode::fixed;
    else if(request=="POST /mode/adaptive HTTP/1.1"&&s.available&&!s.fsr)change.mode=Mode::adaptive;
    else if(request=="POST /engine/fsr HTTP/1.1"){change.fsr=true;change.mode=Mode::fixed;change.amdError=false;}
    else if(request=="POST /engine/neural HTTP/1.1"&&s.available){change.fsr=false;if(old==Mode::off)change.mode=Mode::fixed;}
    else if(request=="POST /base/30 HTTP/1.1")change.base=30;
    else if(request=="POST /base/40 HTTP/1.1")change.base=40;
    else if(request=="POST /base/60 HTTP/1.1")change.base=60;
    else if(request=="POST /target/60 HTTP/1.1")change.target=60;
    else if(request=="POST /target/90 HTTP/1.1")change.target=90;
    else if(request=="POST /target/120 HTTP/1.1")change.target=120;
    else if(request=="POST /quality/0 HTTP/1.1"){change.quality=0;change.autoStart();change.failed=false;}
    else if(request=="POST /quality/540 HTTP/1.1"){change.quality=540;change.failed=false;}
    else if(request=="POST /quality/720 HTTP/1.1"){change.quality=720;change.failed=false;}
    else if(request=="POST /quality/900 HTTP/1.1"){change.quality=900;change.failed=false;}
    else if(request=="POST /quality/1080 HTTP/1.1"){change.quality=1080;change.failed=false;}
    else if(request=="POST /quality/1440 HTTP/1.1"){change.quality=1440;change.failed=false;}
    else if(request!="GET /status HTTP/1.1")return response("404 Not Found","{}");
    if(old!=s.mode||base!=s.base||goal!=s.target||fsr!=s.fsr)change.resetMeter();
    using std::to_string;
    return response("200 OK",std::string(R"({"mode":")")+name(s.mode)+
        R"(","saved":)"+to_string(s.saved)+R"(,"menu":)"+to_string(s.menu)+R"(,"appState":)"+to_string(s.appState)+R"(,"gameKind":)"+to_string(s.gameKind)+
        R"(,"appTitle":")"+s.appTitle+R"(","detection":)"+to_string(s.detection)+
        R"(,"displayFps":)"+to_string(s.displayFps)+R"(,"displaySource":)"+to_string(s.displaySource)+
        R"(,"prefPending":)"+to_string(s.prefPending)+R"(,"prefLive":)"+to_string(s.prefLive)+R"(,"prefEnabled":)"+to_string(s.prefEnabled)+R"(,"prefResult":)"+to_string(s.prefResult)+
        R"(,"overlayFrame":)"+to_string(s.overlayFrame)+R"(,"overlayCapable":)"+to_string(s.overlayCapable)+
        R"(,"registration":)"+to_string(s.registration)+R"(,"installErr":)"+to_string(s.installErr)+R"(,"installStep":)"+to_string(s.installStep)+
        R"(,"engine":")"+(s.mode==Mode::off?"off":s.fsr?"fsr":"neural")+R"(","base":)"+to_string(s.base)+
        R"(,"available":)"+to_string(s.available)+R"(,"target":)"+to_string(s.target)+
        R"(,"quality":)"+to_string(s.quality)+R"(,"work":)"+to_string(s.work)+
        R"(,"ms":)"+to_string(s.ms)+R"(,"mib":)"+to_string(s.bytes/1048576)+
        R"(,"source":)"+to_string(s.realFps)+R"(,"gen":)"+to_string(s.genFps)+
        R"(,"out":)"+to_string(s.outFps)+R"(,"rate":)"+to_string(s.rate())+
        R"(,"direct":)"+to_string(s.direct)+R"(,"readbackOK":)"+to_string(s.readbackOK)+
        R"(,"serviceCpu":)"+to_string(s.serviceCpu)+R"(,"previewId":)"+to_string(s.previewId)+
        R"(,"imageSamples":)"+to_string(s.imageSamples)+R"(,"change":)"+to_string(s.change)+
        R"(,"bridge":)"+to_string(s.bridge)+R"(,"online":)"+to_string(s.online)+R"(,"aq":)"+to_string(s.aq)+R"(,"applied":)"+to_string(s.applied)+
        R"(,"upscale":)"+to_string(s.upscale)+
        R"(,"dynamic":)"+to_string(s.dynamic)+
        R"(,"low":)"+to_string(s.low)+
        R"(,"mini":)"+to_string(s.mini)+
        R"(,"amdError":)"+to_string(s.amdError)+
        R"(,"cpuSource":)"+to_string(s.cpuSource)+
        R"(,"cpuMs":)"+to_string(s.cpuMs)+
        R"(,"paceMs":)"+to_string(s.paceMs)+
        R"(,"submit":)"+to_string(s.fps)+
        R"(,"cpu":)"+to_string(s.cpu)+
        R"(,"gpuBudget":)"+to_string(s.gpu)+
        R"(,"gpuMs":)"+to_string(s.gpuMs)+
        R"(,"ram":)"+to_string(s.ram)+
        R"(,"peak":)"+to_string(s.peak)+
        R"(,"lowActive":)"+to_string(s.lowActive)+
        R"(,"waitMs":)"+to_string(s.waitMs)+
        R"(,"lowFps":)"+to_string(s.lowFps)+
        R"(,"sharp":)"+to_string(s.sharp)+
        R"(,"guard":)"+to_string(s.guard)+
        R"(,"cut":)"+to_string(s.cut)+R"(,"bench":)"+to_string(s.bench)+
        R"(,"left":)"+to_string(s.left)+R"(,"avg":)"+to_string(s.benchFps)+
        R"(,"gpu":)"+to_string(s.gpuSamples?s.benchMs:-1)+R"(,"jitter":)"+to_string(s.jitter)+
        R"(,"worst":)"+to_string(s.worst)+
        R"(,"failed":)"+to_string(s.failed)+"}");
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
