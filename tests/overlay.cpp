// The overlay's safety behaviour with a simulated console. Needs a writable /data/rkfg.
#include "overlay/overlay.hpp"
#include "flips.h"
#include "ps5_injection.hpp"
#include "ps5_platform.hpp"
#include "sensors.h"
#include "prefbar/telemetry_wire.h"
#include <arpa/inet.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
static std::atomic<int> shell{61},installs{0},game{1},slow{0},sampled{0};
static std::atomic<double> fps{60};
namespace prefbar::ps5{
uint32_t firmware_sdk_version()noexcept{return 0x12020001;}
bool ensure_shellui_renderer(){++installs;if(slow)usleep(1500000);slow=0;return true;}
pid_t observe_shellui_pid()noexcept{return shell;}
ProcessLookupResult find_game_process(const GameApplicationIdentity*,pid_t)noexcept{
    ProcessLookupResult r;r.size_query_rc=r.data_query_rc=0;
    if(game){r.pid=r.tracked_pid=99;r.tracked_process_count=1;r.launch_identity.app_id=5;snprintf(r.launch_identity.title_id,10,"PPSA38500");r.tracked_identity=r.launch_identity;}
    return r;}
}
extern "C"{
void sensors_sample(sensors_t*s,int){*s={};s->have_fan=1;s->fan=45;++sampled;}
int flips_poll(uint64_t){return 1000;}
void flips_reset(void){}
flips_t flips_read(uint64_t){double f=fps;return f>0?flips_t{f,1000/f,50}:flips_t{-1,-1,-1};}
}
using namespace rkfg;
static int sock;static Control c;static bool shown;static int rows;static int failures;
static double now(){timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
static void drain(){prefbar_wire_t p;for(ssize_t n;(n=recv(sock,&p,sizeof p,MSG_DONTWAIT))>0;){
    if(!prefbar_wire_valid(&p,size_t(n))){puts("invalid packet");++failures;}rows=p.rows;shown=p.flags&PREFBAR_WIRE_FLAG_OVERLAY_ENABLED;}}
static void run(double s){for(double e=now()+s;now()<e;usleep(20000)){overlay::flips(c);overlay::tick(c,now());drain();}}
// Waits for the expected visibility and prints how long it took.
static void expect(const char* what,bool want,double limit,int state=99){
    double t=now();while(now()-t<limit&&(shown!=want||(state!=99&&c.ovlState!=state)))run(.05);
    bool ok=shown==want&&(state==99||c.ovlState==state);if(!ok)++failures;
    printf("%-34s %s %.1f s (visible=%d state=%d)\n",what,ok?"ok  ":"FAIL",now()-t,shown,c.ovlState);
}
static void check(const char* what,bool ok){if(!ok)++failures;printf("%-34s %s\n",what,ok?"ok":"FAIL");}
int main(){
    unlink("/data/rkfg/disable");
    sock=socket(AF_INET,SOCK_DGRAM,0);sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(PREFBAR_WIRE_PORT);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    if(bind(sock,(sockaddr*)&a,sizeof a))return 2;
    overlay::init();c.prefEnabled=true;
    expect("game starts",true,6,1);
    run(1);expect("steady",true,1);
    fclose(fopen("/data/rkfg/disable","w"));expect("disable file",false,3,-2);
    unlink("/data/rkfg/disable");expect("disable file removed",true,4,1);
    run(2.5);fps=-1;run(3);check("short loading stall stays visible",shown);
    expect("game freezes",false,6,-3);
    run(2);int before=sampled;run(2.5);check("sensors stop while hidden",sampled==before);
    fps=60;expect("game recovers",true,4,1);
    shell=62;expect("ShellUI restarts once",true,8,1);run(3);check("renderer restored once",installs==2);
    shell=63;run(8);check("no third attempt",installs==2&&c.ovlState==-1);
    game=0;expect("game exits",false,6);
    c.prefEnabled=false;run(1);c.prefEnabled=true;run(3);
    double t=now();game=1;while(!shown&&now()-t<9)run(.05);double took=now()-t;printf("a new game waits %.1f s\n",took);check("at least three seconds",took>=4&&took<7);
    c.prefEnabled=false;run(2);t=now();c.prefEnabled=true;run(.3);check("switching on in a game is instant",shown);
    check("readings share rows",rows<=4);
    game=0;run(3);
    c.prefEnabled=false;run(1);c.prefEnabled=true;
    fps=60;slow=1;overlay::quit();drain();check("stop hides it",!shown);
    printf("%s\n",failures?"FAILED":"overlay OK");return failures!=0;
}
