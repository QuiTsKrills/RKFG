// The engine in games it knows nothing of, against a stand-in game. any <lsfg4.bin> <mode>
#define _GNU_SOURCE
#include "engine/src/engine.h"
#include "engine/src/any.h"
#include "engine/src/lsfg.h"
#include "engine/src/textures.h"
#include <assert.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
struct wish wish={.on=1,.percent=55,.fixes=49,.current=1,.queue=2,.fsr=2,.target=60};char game_title[16]="PPSA00001";
static pthread_mutex_t drawing=PTHREAD_MUTEX_INITIALIZER;static volatile int phase,gone;static volatile unsigned g10,a10;static char why[200];
void say(const char*f,...){va_list a;va_start(a,f);printf("  ");vprintf(f,a);puts("");va_end(a);fflush(stdout);}
void report(enum phase p,const char*w){phase=p;snprintf(why,sizeof why,"%s",w?w:"");}static int least;void lowest(int f){least=f;}void rates(unsigned a,unsigned b,int u){(void)u;g10=a;a10=b;}
double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}void nap(unsigned ms){usleep(ms*1000);}
enum life game_life(pid_t p){(void)p;return gone?GONE:ALIVE;}int hold(pid_t p,int on){(void)p;if(on)pthread_mutex_lock(&drawing);else pthread_mutex_unlock(&drawing);return 1;}
int peek(pid_t p,uint64_t a,void*t,size_t n){(void)p;if(gone)return -1;memcpy(t,(void*)a,n);return 0;}int poke(pid_t p,uint64_t a,const void*f,size_t n){(void)p;if(gone)return -1;memcpy((void*)a,f,n);__sync_synchronize();return 0;}
int patch(pid_t p,uint64_t a,const void*f,size_t n){return poke(p,a,f,n);}int executable(pid_t p,uint64_t a,size_t n){(void)p;(void)a;(void)n;return 1;}int console_awake(void){return 1;}
// the kernel's records: a system library first, then the game's own library that makes the display calls, then the program
static int lib_late;static volatile int lib_there=1;struct rela{uint64_t o,i,a;};struct sym{uint32_t n;uint32_t x;uint64_t v,s;};
static char names[512];static struct sym symbols[16];static struct rela jumps[2][16];static int jn[2];
static const char*ID[]={"pO96TwzOm5E","rKBUtgRrtbk","YUeqkyT7mEQ","U46NwOiJpys","UglJIZjGssM","CBiu4mCE1DA","B+vc2AO2Zrc"};
#define LIB 0x3000000ull
int kernel_read(uint64_t a,void*t,size_t n){memcpy(t,(void*)a,n);return 0;}
int modules(pid_t p,struct module_info*m,int most){(void)p;(void)most;int n=0;memset(m,0,sizeof*m*3);if(!jn[0]){int o=1;strcpy(names+o,"abcdefghijk#A#B");symbols[1].n=o;o+=16;for(int i=0;i<7;i++){strcpy(names+o,ID[i]);strcat(names+o,"#C#D");symbols[2+i].n=o;o+=16;}
  jumps[0][jn[0]++]=(struct rela){0x210100,1ull<<32|7};jumps[0][jn[0]++]=(struct rela){0x210000,2ull<<32|7};for(int i=1;i<7;i++)jumps[1][jn[1]++]=(struct rela){0x100000+0x10000+8*i,(uint64_t)(2+i)<<32|(i&1?6:7)};jumps[1][jn[1]++]=(struct rela){0,(uint64_t)1<<32|8};}
 m[n]=(struct module_info){.base=0x800000000,.size=0x100000,.path="/x/common/lib/libkernel.sprx"};n++;
 if(lib_there){m[n]=(struct module_info){.base=LIB,.size=0x200000,.text=0x80000,.data=0,.data_size=0x100000,.virtual_base=0,.room=0,.symbols=(uint64_t)symbols,.symbols_size=sizeof symbols,.names=(uint64_t)names,.names_size=sizeof names,.jumps={(uint64_t)jumps[1]},.jumps_size={jn[1]*24},.path="/app0/engine.prx"};n++;}
 m[n]=(struct module_info){.base=GAME,.size=0x400000,.text=0x100000,.data=GAME+0x200000,.data_size=0x200000,.room=GAME+0x180000,.symbols=(uint64_t)symbols,.symbols_size=sizeof symbols,.names=(uint64_t)names,.names_size=sizeof names,.jumps={(uint64_t)jumps[0]},.jumps_size={jn[0]*24},.path="/app0/eboot.bin"};n++;return n;}
// the system
static uint8_t*gpu;static int buffers_n=3,refuse,tight,given,full,small_buffer,cpu,hz=60,fp;static unsigned flips[16],own_seen,distinct,shown_n;static int on_screen=-1;static void seen_flip(int b){shown_n++;if(b!=on_screen){distinct++;on_screen=b;}}static uint64_t vb;static int rate=-1;static struct{int n;uint64_t at[8],attr[10];int start;}reg[8];
static uint32_t w0,h0;static uint64_t total(void){return 0x300000000;}
static int left=0x40000000,early;static uint64_t pic_at;
static int alloc(int64_t a,int64_t b,uint64_t n,uint64_t al,int type,int64_t*o){(void)al;(void)a;assert(type==12&&b==0x300000000&&(n==ANY_BLOCK||n==ANY_PICTURE||n==any_picture(w0,h0)));if(full||given||(int64_t)n>left)return(int)0x80020023;left-=n;*o=0x1000000+n;return 0;}
static int map(void**to,uint64_t n,int pr,int f,int64_t ph,uint64_t al){(void)f;(void)ph;(void)al;assert(pr==0x33);static uint64_t next=0x10a0000000;const uint64_t at=n==ANY_BLOCK?0x1090000000:next;if(n!=ANY_BLOCK)next+=0x4000000;uint8_t*g=mmap((void*)at,n,3,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);assert(g!=MAP_FAILED);if(n==ANY_BLOCK)gpu=g;else if(!pic_at)pic_at=at;*to=g;return 0;}
static int flexed;static int flexible(void**to,uint64_t n,int pr,int f){(void)f;assert(n==ANY_BLOCK);if(full)return(int)0x80020023;flexed=1;return map(to,n,pr,0,0,0);}
static int release(int64_t p,uint64_t n){(void)p;(void)n;return 0;}static void*mm(void*a,uint64_t n,int p,int f,int fd,int64_t o){(void)f;(void)fd;(void)o;return mmap(a,n,p,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);}static int slp(unsigned u){usleep(u);return 0;}
static int registerb(int h,int set,int start,uint64_t(*b)[4],int n,uint64_t*at,int cat,void*o){(void)o;assert(h==7&&cat==0&&set<8);if(refuse&&n>buffers_n)return(int)0x80290001;reg[set].n=n;reg[set].start=start;for(int i=0;i<n;i++)reg[set].at[i]=b[i][0];memcpy(reg[set].attr,at,80);return 0;}
static int unregisterb(void*a,uint64_t n){given++;return munmap(a,n);}
static int allocmain(uint64_t n,uint64_t al,int t,int64_t*o){(void)n;(void)al;(void)t;*o=0;return tight&&!given?(int)0x80020023:0;}static int allocgame(int64_t a,int64_t b,uint64_t n,uint64_t al,int t,int64_t*o){(void)a;(void)b;return allocmain(n,al,t,o);}static int available(int64_t a,int64_t b,uint64_t c,int64_t*d,uint64_t*e){(void)a;(void)b;(void)c;*d=0;*e=left;return 0;}
struct list{uint32_t*bottom,*top,*up,*down;uint64_t grow,context;};
static uint32_t safe(uint32_t**w,uint32_t n,uint32_t z,uint32_t h,int i){assert(n==32&&!z&&h==7&&i>=buffers_n&&i<buffers_n+3);for(int k=0;k<32;k++)(*w)[k]=0xaaaa0000+k;*w+=32;return 0;}
#define FLIP 0xF11F0000u
static void*dcbflip(struct list*l,int h,int i,unsigned m,int64_t a){assert(h==7&&i<16&&a==1234);(void)m;*l->up++=FLIP|i;l->up+=5;return l;}
static int cpuflip(int h,int i,unsigned m,int64_t a){assert(h==7&&a==1234);(void)m;flips[i]++;return 0;}
static int setrate(int h,int r){assert(h==7);rate=r;return 0;}
static int pending(int h,uint64_t*s){(void)h;memset(s,0,64);return 0;}static int vblank(int h,uint64_t*s){(void)h;s[0]=vb;return 0;}
static int asks;static int offers(int h,unsigned m,void*a,void*b,void*c){(void)h;(void)m;(void)a;(void)b;(void)c;asks++;return 1;}static int output(int h,unsigned m,void*a,void*b,void*c){(void)h;(void)m;(void)a;(void)b;(void)c;(void)0;if(m==15)hz=120;else hz=60;return 0;}
static uint64_t code_of_output(void);static int home;static int sysstatus(uint8_t*t){t[5]=home;return 0;}
static volatile int state_bad;static uint64_t pic[8];static int newest=-1,before=-1,frames_checked,extra_at=-1;
// what the GPU would do: walks a buffer, checks which pictures the list reads, counts flips
static struct any*shared(void){static struct any*a;for(uint64_t p=GAME+0x170000;!a&&p<GAME+0x180000;p+=16)if(*(uint64_t*)p==ANY_MAGIC)a=(struct any*)p;return a;}
static void gpu_runs(const uint32_t*w,uint32_t n){struct any*s=shared();uint32_t start=~0u;for(uint32_t i=0;i<n;i++){if(w[i]==0xaaaa001f)start=i+1;if((w[i]&0xffff0000u)==FLIP){int b=w[i]&15;seen_flip(b);flips[b]++;if(b>=buffers_n)extra_at=1;}}
 if(start==~0u)return;for(int q=0;q<ANY_PLANS*2;q++){const struct any_list*l=&s->list[q/2][q&1];if(!l->words||start+l->words>n||w[start+l->at[0]]<l->base[0]||w[start+l->at[0]]>=l->base[0]+l->size[0]*buffers_n*buffers_n)continue;
  {int fits=1;for(int k=0;k<l->spots;k++)fits&=w[start+l->at[k]]>=l->base[k]&&w[start+l->at[k]]<l->base[k]+l->size[k]*buffers_n*buffers_n;if(!fits||l->spots>4||l->spots<2)continue;}int newer=0,older=0;for(int k=0;k<l->spots;k++){assert(w[start+l->at[k]+1]==0xc0031500u);const uint32_t*t=(uint32_t*)(0x1000000000ull|w[start+l->at[k]]);for(unsigned j=0;j<l->size[k]/4;j+=8)for(int b=0;b<buffers_n;b++)if(t[j]==(uint32_t)(pic[b]>>8)&&(t[j+1]&0xff)==(pic[b]>>40)&&t[j+2]){frames_checked++;if(b==newest)newer++;else if(b==before)older++;else state_bad++;}}
  if(before>=0&&(newer<2||older<1))state_bad++;}}
static int submit(const struct{const uint32_t*w;uint32_t n,z;}*d){assert(!d->z&&d->n&&d->n<=0x10000);if((uint64_t)d->w>=(uint64_t)gpu&&(uint64_t)d->w<(uint64_t)gpu+0x5000000)own_seen++;gpu_runs(d->w,d->n);return 0;}
uint64_t symbol(pid_t p,const char*lib,const char*n){(void)p;(void)lib;static const struct{const char*n;void*f;}T[]={{"sceKernelGetDirectMemorySize",total},{"sceVideoOutRegisterBuffers2",registerb},{"sceAgcDcbSetFlip",dcbflip},{"sceVideoOutSubmitFlip",cpuflip},{"sceAgcDriverSubmitDcb",submit},{"sceVideoOutSetFlipRate",setrate},{"sceKernelAllocateDirectMemory",alloc},{"sceKernelMapDirectMemory",map},{"sceKernelReleaseDirectMemory",release},{"mmap",mm},{"sceKernelUsleep",slp},{"sceAgcDriverWaitUntilSafeForRendering",safe},{"sceVideoOutGetFlipStatus",pending},{"sceVideoOutGetVblankStatus",vblank},{"sceVideoOutIsOutputSupported",offers},{"sceVideoOutConfigureOutput",output},{"sceKernelMapFlexibleMemory",flexible},{"sceKernelMunmap",unregisterb},{"sceKernelAllocateMainDirectMemory",allocmain},{"sceKernelAvailableDirectMemorySize",available},{"sceSystemServiceGetStatus",sysstatus}};for(unsigned i=0;i<sizeof T/sizeof*T;i++)if(!strcmp(n,T[i].n))return(uint64_t)T[i].f;assert(!"symbol");}
// the game: its imports lie in its data
#define SLOT(i) (*(uint64_t*)((i)?LIB+0x110000+8*(i):GAME+0x210000))
static uint32_t words[0x20000];static int late;static volatile int fps=30,again,shuffle;static volatile uint64_t memory_seen;
static void setup(int set){uint64_t b[8][4]={{0}},at[10]={0};for(int i=0;i<buffers_n;i++)b[i][0]=pic[i]=0x1020000000ull+(uint64_t)(i+4*set)*0x2000000;((uint32_t*)at)[3]=w0;((uint32_t*)at)[4]=h0;at[4]=fp?0xc001000000000000ull:set?0x8100070422000000ull:0x8000000022000000ull;((int(*)(int,int,int,void*,int,void*,int,void*))SLOT(1))(7,set,0,b,buffers_n,at,0,0);}
static void*play(void*x){(void)x;if(lib_late){sleep(2);lib_there=1;usleep(200000);}if(!late)usleep(300000);pthread_mutex_lock(&drawing);memory_seen=((uint64_t(*)(void))SLOT(0))();{int64_t o;assert(!((int(*)(uint64_t,uint64_t,int,int64_t*))SLOT(6))(1,1,0,&o)||tight&&late);}setup(0);((int(*)(int,int))SLOT(5))(7,1);pthread_mutex_unlock(&drawing);
 int k=0;double due=now();while(!gone){pthread_mutex_lock(&drawing);if(again){again=0;setup(0);k=0;newest=before=-1;}
  before=newest;newest=k;struct list l={words,words+0x20000,words+16,small_buffer?words+136:words+0x1ff00,0,0};
  if(cpu){((int(*)(int,int,unsigned,int64_t))SLOT(3))(7,k,1,1234);}
  else{((void*(*)(void*,int,int,unsigned,int64_t))(SLOT(2)==LIB+0x500?(uint64_t)dcbflip:SLOT(2)))(&l,7,k,1,1234);struct{const uint32_t*w;uint32_t n,z;}d={words,(uint32_t)(l.up-words),0};((int(*)(void*))SLOT(4))(&d);memset(words,0,4*0x8000);}
  if(shuffle&&buffers_n>2){int n;do n=rand()%buffers_n;while(n==k);k=n;}else k=(k+1)%buffers_n;
  pthread_mutex_unlock(&drawing);due+=1./fps;double t=now();if(t<due)usleep((due-t)*1e6);else due=t;}return 0;}
static void*screen(void*x){(void)x;while(!gone){usleep(1000000/hz);vb++;}return 0;}
static void*engine(void*x){(void)x;any_session(77);return 0;}
#include "any_code.h"
static uint64_t code_of_output(void){for(uint64_t p=GAME+0x170000;p<GAME+0x180000;p+=16)if(!memcmp((void*)p,ANY_CODE,8)&&((uint64_t)shared()-p)==((sizeof ANY_CODE+15)&~15u))return p+ANY_OUTPUT;abort();}
#define UNTIL(c,s) do{const double t=now();while(!(c)){if(now()-t>s){printf("line %d: %s; phase %d %s, %u + %u\n",__LINE__,#c,phase,why,g10,a10);abort();}usleep(10000);}}while(0)
int main(int c,char**v){assert(c>2);const char*m=v[2];w0=3840;h0=2160;{FILE*f=fopen(v[1],"rb"),*o=fopen(LSFG_FILE,"wb");static char b[LSFG_MOST];size_t n=fread(b,1,sizeof b,f);fwrite(b,1,n,o);fclose(o);fclose(f);}
 assert(mmap((void*)GAME,0x400000,7,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)==(void*)GAME);const char*N[]={"sceKernelGetDirectMemorySize","sceVideoOutRegisterBuffers2","sceAgcDcbSetFlip","sceVideoOutSubmitFlip","sceAgcDriverSubmitDcb","sceVideoOutSetFlipRate","sceKernelAllocateMainDirectMemory"};assert(mmap((void*)LIB,0x200000,7,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)==(void*)LIB);for(int i=0;i<7;i++)SLOT(i)=i==2?LIB+0x500:symbol(0,"",N[i]);if(!strcmp(m,"library"))lib_there=0,lib_late=1;
 if(!strcmp(m,"small"))small_buffer=1;if(!strcmp(m,"cpu"))cpu=1;if(!strcmp(m,"two")){buffers_n=2;w0=2560;h0=1440;}if(!strcmp(m,"fast"))fps=60;if(!strcmp(m,"full"))full=1;if(!strcmp(m,"fp"))fp=1;if(!strcmp(m,"odd")){w0=3200;h0=1800;}if(!strncmp(m,"fsr",3))wish.fsr=1;if(!strcmp(m,"adapt")||!strcmp(m,"few")){wish.fsr=1;wish.adaptive=1;wish.target=120;}if(!strcmp(m,"adaptlsfg")){wish.adaptive=1;wish.target=120;}if(!strcmp(m,"sag")){wish.fsr=1;wish.adaptive=1;wish.target=120;fps=60;}if(!strcmp(m,"few"))left=ANY_BLOCK+ANY_PICTURE+0x100000;if(!strcmp(m,"fsrodd")){w0=3200;h0=1800;}if(!strcmp(m,"fsrtwo"))buffers_n=2;if(!strcmp(m,"lost"))fps=60,wish.force=1;if(!strcmp(m,"force"))fps=60,wish.force=1;if(!strcmp(m,"split"))left=ANY_PICTURE+0x100000;if(!strcmp(m,"tight"))tight=1;if(!strcmp(m,"refuse"))refuse=1;if(!strcmp(m,"late"))late=1;if(!strcmp(m,"ps4"))strcpy(game_title,"CUSA00001");if(!strcmp(m,"shuffle"))shuffle=1;
 pthread_t e,g,s;if(!late)pthread_create(&e,0,engine,0);pthread_create(&g,0,play,0);if(late){sleep(1);pthread_create(&e,0,engine,0);}pthread_create(&s,0,screen,0);
 const char*no=!strcmp(m,"full")||!strcmp(m,"tight")?"Not enough memory in this game":!strcmp(m,"fp")||!strcmp(m,"refuse")?"Not supported in this game":!strcmp(m,"odd")?"Needs 4K, 1440p or 1080p":!strcmp(m,"ps4")?"PS4 games are not supported":0;
 if(late)UNTIL(phase==LATE,30);else if(no){UNTIL(phase==FAILED&&!strcmp(why,no),30);unsigned a=flips[0];usleep(500000);assert(flips[0]>a);}
 else{if(!strcmp(m,"fast")){UNTIL(phase==FAST,40);assert(!asks);wish.target=120;}
  UNTIL(phase==RUNNING&&a10>250,40);assert(memory_seen==0x300000000-(!strcmp(m,"split")?ANY_PICTURE:(wish.adaptive&&strcmp(m,"few")?3:1)*ANY_PICTURE+ANY_BLOCK)&&flexed==!strcmp(m,"split"));assert(!state_bad&&frames_checked>20&&extra_at==1);unsigned r0=0,x0=0;for(int i=0;i<buffers_n;i++)r0+=flips[i];for(int i=buffers_n;i<16;i++)x0+=flips[i];sleep(2);unsigned r=0,x2=0;for(int i=0;i<buffers_n;i++)r+=flips[i];for(int i=buffers_n;i<16;i++)x2+=flips[i];r-=r0;x2-=x0;printf("%s: %u + %u flips in 2 s\n",m,r,x2);assert((wish.adaptive||abs((int)r-2*fps)<8&&abs((int)r-(int)x2)<8)&&rate==0);if(!strcmp(m,"force")){assert(asks==1&&hz==120);{struct any*q=shared();assert(!((int(*)(int,unsigned,void*,void*,void*))(q->fn_output?code_of_output():0))(7,1,0,0,0)&&hz==120&&q->mode_calls==1);}wish.on=0;UNTIL(phase==PAUSED&&!a10&&rate==1,5);}else assert(1);if(small_buffer||cpu)assert(own_seen>50);else assert(!own_seen);
  assert(reg[0].n==buffers_n+(wish.adaptive?!strcmp(m,"few")?1:3:1)&&reg[0].at[buffers_n]==pic_at&&!given);
  if(!strcmp(m,"lost")){hz=60;UNTIL(phase!=RUNNING,5);UNTIL(phase==RUNNING&&a10>550&&hz==120,40);}
  if(!strcmp(m,"fsr")){wish.fsr=2;UNTIL(phase==LOADING,5);UNTIL(phase==RUNNING&&a10>250,40);wish.fsr=1;UNTIL(phase==LOADING,5);UNTIL(phase==RUNNING&&a10>250,40);assert(!state_bad);}
  if(!strcmp(m,"sag")){UNTIL(shared()->slots==2&&a10>550,30);fps=43;UNTIL(shared()->slots==3,15);sleep(3);const unsigned a=distinct;sleep(3);printf("sag: %u + %u, %.0f pictures\n",g10,a10,(distinct-a)/3.);assert(abs((int)(distinct-a)/3-120)<4);fps=60;UNTIL(shared()->slots==2,60);sleep(2);assert(g10>570&&!state_bad);}
  if(!strncmp(m,"adapt",5)||!strcmp(m,"few")){static const int G[]={120,97,75,60,45};const int lsfg=!strcmp(m,"adaptlsfg"),few=!strcmp(m,"few");
   for(int f=0;f<3;f++){fps=(int[]){30,40,60}[f];if(f){wish.on=0;UNTIL(phase==PAUSED,5);wish.on=1;UNTIL(phase==RUNNING&&(int)g10>fps*9,40);assert(least==(fps==60?60:30));}
    for(int i=0;i<5;i++){wish.target=G[i];sleep(3);const unsigned a=distinct,b=shown_n;unsigned x=0,x1=0;for(int k=0;k<16;k++)x+=flips[k];const double t=now();sleep(3);const double d=now()-t;for(int k=0;k<16;k++)x1+=flips[k];
     int most=lsfg?(fps==40?120:2*fps):few?2*fps:120,want=G[i]<fps?fps:G[i]>most?most:G[i];const double got=(distinct-a)/d,all=(shown_n-b)/d;printf("%s: game %d, goal %d: %.1f pictures, %.1f flips a second\n",m,fps,G[i],got,all);assert(abs((int)(got+.5)-want)<=3&&got<=want+3&&all>113&&all<124);}}
   assert(!state_bad);}
  if(!strcmp(m,"three")){again=1;UNTIL(phase==LOADING,5);UNTIL(phase==RUNNING&&a10>250,40);assert(!state_bad);home=1;UNTIL(phase==HOME,4);home=0;UNTIL(phase==RUNNING&&a10>250,10);wish.on=0;UNTIL(phase==PAUSED&&!a10&&rate==1,5);wish.on=1;UNTIL(phase==RUNNING&&a10>250,15);wish.fsr=0;UNTIL(phase==FAILED,4);}
 }
 gone=1;pthread_join(e,0);pthread_join(g,0);pthread_join(s,0);printf("any %s OK\n",m);}
