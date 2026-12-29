// Simulated display counters: steady rates, and one 50 ms hitch per 100 frames.
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
static uint64_t sim_ns,sim_count;
static int fake_ioctl(int fd,unsigned long req,void* arg){
    uint64_t* a=arg;((uint64_t*)a[2])[1]=1000+sim_count;(void)fd;(void)req;return 0;}
#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>
#define ioctl fake_ioctl
#define open(...) 99
#define close(x) ((void)0)
#include "../overlay/prefbar/src/flips.c"
static flips_t run(double frame,int hitch,int* reads){
    double next=0,t=0;int n=0;flips_t f={0};double report=1000;*reads=0;flips_reset();sim_count=0;
    while(t<12000){
        while(t>=next){++sim_count;next+=hitch&&++n%hitch==0?50:frame;}
        int wait=flips_poll((uint64_t)(t*1e6)+1);assert(wait>0);++*reads;
        if(t>=report){f=flips_read((uint64_t)(t*1e6)+1);report+=1000;}
        t+=wait/1000.+.06; // usleep overshoots a little
    }
    *reads/=12;printf("%5.1f FPS: ms %.2f low %.1f, %d reads/s\n",f.fps,f.ms,f.low,*reads);return f;
}
int main(void){
    int reads;flips_t f=run(1000/60.,0,&reads);assert(f.low>55&&f.fps>58.5&&reads<450);
    f=run(1000/30.,0,&reads);assert(f.low>28.5&&f.fps>29.2);
    f=run(1000/120.,0,&reads);assert(f.fps>117&&f.low>100);
    f=run(1000/60.,100,&reads);assert(f.low>19&&f.low<21.5);
    return 0;
}
