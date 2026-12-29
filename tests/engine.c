// The whole engine against a stand-in game: its memory lies at the real addresses in this process, a thread draws 30 frames
// a second through the patched call, and the system functions are ours. Usage: engine [hdr]
#define _GNU_SOURCE
#include "engine/src/engine.h"
#include "engine/src/textures.h"
#include "engine/data/buffers.h"
#include "engine/src/fsr.h"
#include "engine/data/fsr.h"
#include "engine/src/lsfg.h"
#include <assert.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
int engine_main(void);char game_title[16]="PPSA38500";void allow_120(int on){(void)on;}void any_session(pid_t p){(void)p;abort();}
struct wish wish={1,55,49,1,2,0,0,60};
static pthread_mutex_t drawing=PTHREAD_MUTEX_INITIALIZER;
static volatile int phase,user,open_,gone,home,fail=2,changed;static volatile unsigned game10,added10;static char why[200];
static volatile unsigned buttons;static volatile int stage_=0; // 1 loading screen, 2 the game
#define MEM 0x1010000000ULL
#define VEC 0x1040000000ULL
#define DEP 0x105e820000ULL
#define HUDT 0x1030000000ULL
static uint8_t*at(uint64_t a){return (uint8_t*)a;}
void say(const char*f,...){va_list a;va_start(a,f);printf("  ");vprintf(f,a);puts("");va_end(a);fflush(stdout);}
void report(enum phase p,const char*w){phase=p;snprintf(why,sizeof why,"%s",w?w:"");}
void rates(unsigned a,unsigned b,int u){game10=a;added10=b;user=u;}
void start_reports(void){}void end_reports(void){}
double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
void nap(unsigned ms){usleep(ms*1000);}
pid_t find_game(void){return open_?77:-1;}
enum life game_life(pid_t p){(void)p;return gone?GONE:ALIVE;}
int hold(pid_t p,int on){(void)p;if(on)pthread_mutex_lock(&drawing);else pthread_mutex_unlock(&drawing);return 1;}
int peek(pid_t p,uint64_t a,void*t,size_t n){(void)p;if(gone)return -1;memcpy(t,at(a),n);return 0;}
int poke(pid_t p,uint64_t a,const void*f,size_t n){(void)p;if(gone)return -1;memcpy(at(a),f,n);__sync_synchronize();return 0;}
int patch(pid_t p,uint64_t a,const void*f,size_t n){return poke(p,a,f,n);}
int executable(pid_t p,uint64_t a,size_t n){(void)p;(void)a;(void)n;return 1;}
uint64_t code_room(pid_t p,size_t n){(void)p;return GAME+0xa000000-n;}
int memory_map(pid_t p,struct span*s,int m){(void)p;(void)m;s[0]=(struct span){MEM,MEM+0x3000000};return 1;}
int console_awake(void){return 1;}void false_alarm(void){}
// the system's side
static uint8_t*gpu;static unsigned flips[16];static int last[2],rate=1;static long total;static int pending;static uint64_t vb;
static uint64_t memsize(void){return 0x400000000;}
static int alloc(int64_t a,int64_t b,uint64_t n,uint64_t al,int type,int64_t*out){(void)a;(void)b;assert(n==MEMORY&&al==0x200000&&type==12);if(fail>0){fail--;return (int)0x80020023;}*out=0x5000000;return 0;}
static int map(void**to,uint64_t n,int prot,int fl,int64_t ph,uint64_t al){(void)fl;(void)al;assert(prot==0x33&&ph==0x5000000);gpu=mmap((void*)0x1090000000,n,3,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);assert(gpu!=MAP_FAILED);*to=gpu;return 0;}
static int unmaps,releases;static int unmap(void*a,uint64_t n){unmaps++;return munmap(a,n);}static int release(int64_t p,uint64_t n){(void)p;(void)n;releases++;return 0;}
static void*mymmap(void*a,uint64_t n,int p,int f,int fd,int64_t o){(void)f;(void)fd;(void)o;return mmap(a,n,p,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);}
static int sleepy(unsigned us){usleep(us);return 0;}
struct list{uint32_t*bottom,*top,*up,*down;uint64_t grow,context;};
static uint32_t waitsafe(uint32_t**w,uint32_t n,uint32_t z,uint32_t h,int i){assert(n==32&&!z&&h==5&&(i==2||i==3));for(int k=0;k<32;k++)(*w)[k]=0xaaaa0000+k;*w+=32;return 0;}
static void*flip(struct list*l,int h,int i,unsigned m,int64_t a){(void)a;assert(h==5&&(m==1||!((struct state*)STATE_AT)->magic));l->up+=6;flips[i]++;last[0]=last[1];last[1]=i;total++;return l;}
static int setrate(int h,int r){assert(h==5);rate=r;return 0;}
static int gamerate(int h,int r){return ((int(*)(int,int))*(uint64_t*)(GAME+0xa3eaab8))(h,r);}
static int status(int h,uint64_t*s){(void)h;memset(s,0,64);s[6]=(uint64_t)pending<<32;return 0;}
static int vblank(int h,uint64_t*s){(void)h;s[0]=vb;return 0;}
static int hz120,asks;static int offers(int h,unsigned m,void*a,void*b,void*c){(void)a;(void)b;(void)c;assert(h==5&&m==15);asks++;return 1;}
static int output(int h,unsigned m,void*a,void*b,void*c){(void)a;(void)b;(void)c;assert(h==5&&m==15);hz120=1;return 0;}
static int sysstatus(uint8_t*t){t[5]=home;return 0;}
static int pad(int h,uint8_t*d){(void)h;*(uint32_t*)d=buttons;d[4]=1;return 0;}
uint64_t symbol(pid_t p,const char*lib,const char*n){(void)p;(void)lib;static const struct{const char*n;void*f;}T[]={{"sceKernelGetDirectMemorySize",memsize},{"sceKernelAllocateDirectMemory",alloc},{"sceKernelMapDirectMemory",map},{"sceKernelMunmap",unmap},{"sceKernelReleaseDirectMemory",release},{"mmap",mymmap},{"sceKernelUsleep",sleepy},{"sceAgcDriverWaitUntilSafeForRendering",waitsafe},{"sceVideoOutSetFlipRate",setrate},{"sceVideoOutGetFlipStatus",status},{"sceVideoOutGetVblankStatus",vblank},{"sceSystemServiceGetStatus",sysstatus},{"sceVideoOutIsOutputSupported",offers},{"sceVideoOutConfigureOutput",output}};
 for(unsigned i=0;i<sizeof T/sizeof*T;i++)if(!strcmp(n,T[i].n))return (uint64_t)T[i].f;assert(!"symbol");return 0;}
static void put(uint64_t a,const void*b,size_t n){memcpy(at(a),b,n);}
#define PUT(a,...) do{const uint8_t b[]={__VA_ARGS__};put(GAME+a,b,sizeof b);}while(0)
static void descriptor(uint64_t to,uint64_t base,uint32_t w,uint32_t h,uint32_t f,uint32_t t){uint32_t d[8]={(uint32_t)(base>>8),(uint32_t)(base>>40&0xff)|f<<20|((w-1)&3)<<30,(w-1)>>2|(h-1)<<14|0x80000000u,0x90000facu|t<<20,0,0x400000,0x7b0000,0};put(to,d,32);}
static void textures(int w,int h,int many){for(int i=0;i<many;i++){uint64_t m=MEM+0x1200000+(uint64_t)i*0x1040;descriptor(m,VEC,w,h,29,27);descriptor(m+64,DEP,w,h,22,24);descriptor(m+128,DEP+0x4000000,w,h,22,24);descriptor(m+192,HUDT,3840,2160,56,27);descriptor(m+256,MEM,1920,1080,56,27);}}
static volatile unsigned period=33300;static uint32_t words[0x10000];static int hz60;static struct list L;static uint32_t first_word;
static void*draw(void*x){(void)x;int k=0;
 while(!gone){pthread_mutex_lock(&drawing);
  if(stage_==2)for(int i=0;i<16;i++)for(int j=0;j<64;j++)((uint32_t*)at(DEP+((2112ull*1188*4/18*(i+1))&~255ull)))[j]=rand()|1;
  L=(struct list){words,words+0x10000,words+16,words+0xF000,0,0};uint32_t*b=L.up;const int cam=total;(void)cam;
  if(stage_){uint8_t d[128]={0};((int(*)(int,uint8_t*))*(uint64_t*)(GAME+0xa3ea780))(3,d);if((buttons&0xc80)==0xc80&&phase>=RUNNING)assert(!(*(uint32_t*)d&0xc80)&&d[4]==0x80);
   ((void*(*)(void*,int,int,unsigned,int64_t))(GAME+0x8522137))(&L,5,k,2-(k&1),9);first_word=b[0];}
  k^=1;pthread_mutex_unlock(&drawing);hz60+=2;vb+=hz120?4:2;usleep(period);}
 return 0;}
static void until(int p,double limit,const char*what){const double t=now();while(phase!=p){if(now()-t>limit){printf("%s: phase %d (%s)\n",what,phase,why);abort();}usleep(20000);}printf("%s: %.1f s\n",what,now()-t);}
static void*engine(void*x){(void)x;engine_main();return 0;}
#define UNTIL(c,s) do{const double t=now();while(!(c)){if(now()-t>(s)){printf("line %d: %s\n",__LINE__,#c);abort();}usleep(10000);}}while(0)
int main(int c,char**v){const int hdr=c>1&&!strcmp(v[1],"hdr");setvbuf(stdout,0,_IOLBF,0);
 assert(mmap((void*)GAME,0x10000000,7,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE|MAP_FIXED_NOREPLACE,-1,0)==(void*)GAME);
 assert(mmap((void*)MEM,0x3000000,3,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)!=MAP_FAILED);assert(mmap((void*)DEP,0x6000000,3,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE|MAP_FIXED_NOREPLACE,-1,0)!=MAP_FAILED);
 mkdir(DIR,0777);unlink(DIR "/state");
 pthread_t e,g;pthread_create(&e,0,engine,0);usleep(300000);assert(phase==0||phase==WAITING);
 // the game's code as shipped
 PUT(0x3e0fb70,0xb8,0x50,0x35,0,0,0xbb,0x80,0x2d,0,0);PUT(0x851e0d5,0xe8,0x06,0x98,0xa4,0);
 static const uint32_t POOL[10]={0xc7a3e1,0xc7a627,0x148f3b7,0x64a230e,0x67a2cf2,0x8480de4,0x84811d7,0x85443a4,0x8b032ec,0x8b03968};const uint64_t pool=0x185c00000;for(int i=0;i<10;i++)put(GAME+POOL[i],&pool,8);
 PUT(0x8522137,0x48,0x83,0xec,0x08,0xe8,0xd0,0x70,0xa4,0,0x48,0x83,0xc4,0x08,0xc3);PUT(0x4067792,0x8a,0x80,0x28,0x05,0,0);PUT(0x64bbf36,0x8a,0x80,0x28,0x05,0,0);
 PUT(0x62eadc0,0xc4,0xe2,0x79,0x18,0x05,0x23,0x0c,0x99,0x03,0xc5,0xf8,0x13,0x87,0x90,0,0,0,0xc3);PUT(0x14e749f,1,2,3,4);
 PUT(0x41ec831,0xc5,0xfa,0x11,0x05,0x67,0xec,0x9b,0x06);PUT(0x3f73ef3,0xc5,0xfa,0x11,0x05,0xa5,0x75,0xc3,0x06);PUT(0xabab4a0,0x89,0x88,0x08,0x3d);const int fast=c>1&&!strcmp(v[1],"fast");if(fast)wish.target=120;
 uint64_t f=(uint64_t)flip;put(GAME+0xa3eb6c0,&f,8);PUT(0x8f69210,0x48,0xb8);put(GAME+0x8f69212,&f,8);PUT(0x8f6921a,0xff,0xe0); /* its own way to the system */f=(uint64_t)pad;put(GAME+0xa3ea780,&f,8);f=(uint64_t)setrate;put(GAME+0xa3eaab8,&f,8);
 *at(FORMAT_AT)=hdr?24:28;open_=1;until(STARTING,2,"start seen");UNTIL(*(uint64_t*)at(GAME+POOL[9])==pool-0xA000000,2);
 UNTIL(*at(GAME+0x62eadc0)==0xb8,2);sleep(1);assert((*at(GAME+0x41ec831)==0x90&&*at(GAME+0xabab4a0)==0x3e)==fast);wish.target=60;
 {float s;memcpy(&s,at(GAME+0x62eadc1),4);assert(s==.55f);assert(!memcmp(at(GAME+0xa000000-0x1900),BUFFER_ROUTINE,sizeof BUFFER_ROUTINE));int32_t r;memcpy(&r,at(GAME+0x851e0d6),4);assert(GAME+0x851e0da+r==GAME+0xa000000-0x1900);assert(*at(GAME+0x14e749f)==1);}
 if(c>1&&!strcmp(v[1],"early")){gone=1;pthread_join(e,0);assert(phase==CLOSED);puts("engine early OK");return 0;}
 // display and loading screen
 uint64_t b0=MEM+0x2000000,b1=MEM+0x2200000,b2=MEM+0x2400000;put(BUFFER0_AT,&b0,8);put(BUFFER1_AT,&b1,8);uint32_t rec[2]={2,2};put(RECORD,rec,8);put(RECORD+8,&b2,8);*(uint32_t*)at(RECORD+0x24)=3;
 pthread_create(&g,0,draw,0);until(LOADING,12,"display settled");stage_=1;const uint32_t hud0=1;(void)hud0;textures(2304,1312,10);
 usleep(6000000);assert(phase==LOADING&&!flips[2]);textures(2112,1188,200);memset(at(MEM+0x1200000+200*0x1040),0,0x1000);
 sleep(5);assert(phase==LOADING);stage_=2;const double t0=now();until(RUNNING,16,"running after the scene appears");UNTIL(added10>270,4);printf("%.1f s after the scene: %u + %u\n",now()-t0,game10,added10);
 assert(rate==0&&gamerate(5,1)==0&&rate==0);assert(last[0]==2||last[1]==2);
 {pthread_mutex_lock(&drawing);struct state*s=(struct state*)STATE_AT;struct picture p={.va=s->va,.game={b0,b1},.extra=b2,.extra2=b2+0x2000000,.hdr=hdr};
  struct search q;memset(&q,0,sizeof q);struct span sp={MEM,MEM+0x3000000};int rd(void*w,uint64_t a,void*t,uint32_t n){(void)w;memcpy(t,at(a),n);return 0;}assert(find_textures(&q,&p,&sp,1,0,rd,0));assert(q.found[0].at==VEC&&q.found[1].at==DEP&&q.found[2].at==HUDT&&q.found[6].at==DEP+0x4000000);memcpy(p.from_game,q.found,sizeof p.from_game);
  const uint32_t h=(uint32_t)(s->history-1)%3;static uint32_t l[0x2000];for(int k=0;k<2;k++){uint32_t n=make_list(&p,l,k,h);assert(n==s->words[k*3+h]&&!memcmp((void*)(s->va+OFF_LISTS+(k*3+h)*LIST_BYTES),l,4*n));if(k==(last[1]&1))assert(!memcmp(words+16+32,l,4*n)&&words[16]==0xaaaa0000);}
  uint8_t*t=calloc(1,table_count()*TABLE);make_tables(&p,t);assert(!memcmp((void*)(s->va+OFF_TABLES),t,table_count()*TABLE));free(t);
  assert(((uint32_t*)(s->va+OFF_UI))[12]==(hdr?0x40000031u:49u));extern const uint8_t weights[],weights_end[],guard_code[];assert(!memcmp((void*)image_at(&p,WEIGHTS_IMAGE),weights,weights_end-weights));assert(!memcmp((void*)(s->va+OFF_GUARD),guard_code,48));pthread_mutex_unlock(&drawing);}
 home=2;until(HOME,3,"home screen");{unsigned a=flips[2];usleep(600000);assert(flips[2]==a);}home=0;until(RUNNING,5,"back");UNTIL(added10>250,4);
 buttons=0xc80;until(PAUSED,3,"shortcut");assert(!user);buttons=0;sleep(1);wish.on=0;sleep(2);wish.on=1;until(RUNNING,3,"on again from RKFG");
 wish.fixes=7;wish.queue=3;UNTIL(((struct state*)STATE_AT)->queue==3&&(hdr||((struct state*)STATE_AT)->ui[12]==7),2);
 pending=5;sleep(1);unsigned w=((struct state*)STATE_AT)->waits;assert(w>0);pending=0;UNTIL(added10>250,5);
 PUT(0x4067792,0x8a,0x80,0x28,0x05,0,0);UNTIL(*at(GAME+0x4067792)==0x30,8);
 if(c>1&&!strcmp(v[1],"fast")){struct state*s=(struct state*)STATE_AT;assert(!asks&&s->frames==1);wish.target=120;const double t=now();UNTIL(s->frames==2,15);printf("two added frames after %.1f s\n",now()-t);assert(asks==1&&hz120&&s->fast);UNTIL(added10>540,5);
  usleep(200000);assert(rate==0&&flips[3]>20&&s->ui[12]==7&&s->queue==4);pthread_mutex_lock(&drawing);struct picture p={.va=s->va,.game={b0,b1},.extra=b2,.extra2=b2+0x2000000};
  struct search q;memset(&q,0,sizeof q);struct span sp={MEM,MEM+0x3000000};int rd(void*w,uint64_t a,void*t,uint32_t n){(void)w;memcpy(t,at(a),n);return 0;}find_textures(&q,&p,&sp,1,0,rd,0);memcpy(p.from_game,q.found,sizeof p.from_game);
  static uint32_t l[0x2000];const int k=last[1]&1;const uint32_t n=make_list2(&p,l,k);printf("list of two: %u words\n",n);assert(n==s->words[6+k]&&n*4<LIST_BYTES&&!memcmp(words+16+64,l,4*n)&&words[16]==0xaaaa0000&&words[48]==0xaaaa0000);
  int third=0,thirds=0,half=0;for(uint32_t i=0;i<n;i++){float f;memcpy(&f,l+i,4);third+=f==1.0f/3;thirds+=f==2.0f/3;half+=f==.5f;}printf("times: %d %d %d\n",third,thirds,half);assert(third==5&&thirds==5&&!half);
  {int g1=0,g2=0,g0=0;for(uint32_t i=0;i<n;i++){g0+=l[i]==(uint32_t)((s->va+OFF_GUARD)>>8);g1+=l[i]==(uint32_t)((s->va+OFF_GUARD+GUARD_ROOM)>>8);g2+=l[i]==(uint32_t)((s->va+OFF_GUARD+2*GUARD_ROOM)>>8);}assert(!g0&&g1==1&&g2==1);
   extern const uint8_t guard_third[],guard_third_end[],guard_thirds[],guard_thirds_end[];assert(!memcmp((void*)(s->va+OFF_GUARD+GUARD_ROOM+52),guard_third+52,guard_third_end-guard_third-52)&&!memcmp((void*)(s->va+OFF_GUARD+2*GUARD_ROOM+52),guard_thirds+52,guard_thirds_end-guard_thirds-52));}
  uint8_t*t2=calloc(1,table_count()*TABLE);make_tables(&p,t2);assert(!memcmp((void*)(s->va+OFF_TABLES),t2,table_count()*TABLE));free(t2);pthread_mutex_unlock(&drawing);
  assert(last[0]==3);home=2;until(HOME,3,"home at 120 Hz");usleep(300000);assert(rate==1);home=0;until(RUNNING,5,"back");UNTIL(rate==0&&added10>540,5);
  wish.target=90;UNTIL(s->four&&s->queue==5,4);{unsigned r0=flips[0]+flips[1],x=flips[2];long c0=s->calls;sleep(1);const long c=s->calls-c0;const unsigned r=flips[0]+flips[1]-r0;printf("90: %ld frames, %u game flips, %u added first\n",c,r,flips[2]-x);assert(r>=2*c-3&&r<=2*c+3);}
  wish.target=120;UNTIL(!s->four,4);{const double t=now();UNTIL(s->four,12);printf("a steady 30 after %.1f s\n",now()-t);assert(s->frames==2&&now()-t>4);}period=50000;UNTIL(s->frames==1,12);UNTIL(rate==1&&s->queue==3&&s->ui[12]==7,3);puts("one added frame when the game is slow");period=33300;wish.target=60;sleep(2);assert(s->frames==1&&rate==1&&asks==1);
  gone=1;pthread_join(e,0);pthread_join(g,0);puts("engine 120 Hz OK");return 0;}
  if(!(c>1&&!strcmp(v[1],"mode"))){struct state*s=(struct state*)STATE_AT;wish.fsr=1;UNTIL(s->number_at[0]&&s->on,6);UNTIL(s->number>20&&!s->gap,5);pthread_mutex_lock(&drawing);
  struct picture p={.va=s->va,.game={b0,b1},.extra=b2,.extra2=b2+0x2000000,.hdr=hdr};struct search q;memset(&q,0,sizeof q);struct span sp={MEM,MEM+0x3000000};int rd(void*w,uint64_t a,void*t,uint32_t n){(void)w;memcpy(t,at(a),n);return 0;}find_textures(&q,&p,&sp,1,0,rd,0);memcpy(p.from_game,q.found,sizeof p.from_game);
  static uint32_t l[0x2000];static uint8_t tb[FSR_TABLES_SIZE],bl[FSR_BLOCKS_SIZE];struct fsr_out o={tb,bl};uint32_t num;const int k=last[1]&1;
  for(int g=1;g<=2;g++){const uint32_t n=make_fsr(&p,l,&o,k,g,&num),w=g==2?6+k:k*3;assert(n==s->words[w]&&num==s->number_at[w]&&n*4<LIST_BYTES&&!memcmp((void*)(s->va+OFF_LISTS+w*LIST_BYTES),l,4*n));printf("FSR list, %d added: %u words\n",g,n);
   if(g==1){assert(words[16+32+num+5]==s->number&&words[16+32+num+12]==s->number&&s->number>3);words[16+32+num+5]=words[16+32+num+12]=0;assert(!memcmp(words+16+32,l,4*n));}}
  for(int g=1;g<=2;g++)make_fsr(&p,l,&o,k^1,g,&num);assert(!memcmp((void*)(s->va+OFF_FSR_TABLES),tb,sizeof tb)&&!memcmp((void*)(s->va+OFF_FSR_BLOCKS),bl,sizeof bl));
  assert(*(uint32_t*)(s->va+OFF_FSR_TAGS)==~0u&&fsr_end()<=OFF_IMAGES+IMAGES[COUNTERS].offset);printf("FSR memory: %.1f MB\n",(fsr_end()-OFF_IMAGES)/1048576.);const uint32_t n0=s->number;(void)n0;pthread_mutex_unlock(&drawing);
  wish.on=0;UNTIL(!s->on,2);usleep(200000);{const uint32_t a=s->number;wish.on=1;UNTIL(s->number!=a,3);assert(s->number>=a+2);}
  wish.fsr=0;UNTIL(!s->number_at[0]&&s->on,6);added10=0;UNTIL(added10>250,5);extern const uint8_t weights[],weights_end[];assert(!memcmp((void*)image_at(&p,WEIGHTS_IMAGE),weights,weights_end-weights));
  /* LSFG4=<lsfg4.bin> of your own: without the file MihawkGen goes on; with it its lists run */
  if(getenv("LSFG4")){unlink(LSFG_FILE);const uint32_t before=s->words[0];wish.fsr=2;sleep(4);UNTIL(s->on,3);assert(!s->needs_last&&s->words[0]==before);added10=0;UNTIL(added10>250,5);wish.fsr=0;sleep(4);
  {FILE*x=fopen(LSFG_FILE,"wb");fwrite(l,1,5000,x);fclose(x);}wish.fsr=2;sleep(4);UNTIL(s->on,3);assert(!s->needs_last&&s->words[0]==before);wish.fsr=0;sleep(4);
  {static char f[LSFG_MOST];FILE*x=fopen(getenv("LSFG4"),"rb");size_t z=fread(f,1,sizeof f,x);fclose(x);x=fopen(LSFG_FILE,"wb");fwrite(f,1,z,x);fclose(x);
   for(int i=0;i<3000;i++){f[(i*7919u)%(((struct lsfg_head*)f)->bytes)]^=1<<i%8;assert(lsfg_open(f,z,3840,2160)!=1);f[(i*7919u)%(((struct lsfg_head*)f)->bytes)]^=1<<i%8;}
   memset((void*)(s->va+OFF_IMAGES),0x55,0x2000000);const double t=now();wish.fsr=2;UNTIL(s->needs_last&&s->on,20);printf("LSFG loaded in %.1f s\n",now()-t);added10=0;UNTIL(added10>250,5);pthread_mutex_lock(&drawing);
   assert(lsfg_open(f,z,3840,2160)==1&&lsfg_open(f,z,2560,1440)==1&&lsfg_open(f,z,1920,1080)==1&&lsfg_open(f,z,1280,720)==-1&&lsfg_open(f,z,3840,2160)==1);static uint8_t data[LSFG_ROOM];const uint32_t size=make_lsfg_data(&p,data);assert(!memcmp((void*)(s->va+OFF_LSFG),data,size));for(uint32_t i=0;i<lsfg_empty();i++)if(((uint8_t*)(s->va+OFF_IMAGES))[i]){assert(0);}
   const int k=last[1]&1;for(int g=1;g<=2;g++){const uint32_t n=make_lsfg(&p,l,k,k,g),w=g==2?6+k:k*3;assert(n&&n==s->words[w]&&!memcmp((void*)(s->va+OFF_LISTS+w*LIST_BYTES),l,4*n));if(g==1)assert(!memcmp(words+16+32,l,4*n));printf("LSFG list, %d added: %u words\n",g,n);}
   {const uint64_t a=s->added;s->gap=1;pthread_mutex_unlock(&drawing);usleep(200000);assert(!s->gap&&s->added>a);}
   wish.fsr=1;UNTIL(s->number_at[0]&&s->on,6);assert(!s->needs_last);wish.fsr=0;UNTIL(!s->number_at[0]&&s->on,6);added10=0;UNTIL(added10>250,5);}}}
 if(!hdr&&!getenv("LSFG4")){textures(2304,1296,200);sleep(20);assert(phase==RUNNING);UNTIL(((struct state*)STATE_AT)->on&&added10>250,20);{uint32_t*l=(uint32_t*)(((struct state*)STATE_AT)->va+OFF_LISTS);int s=0;for(int i=0;i<2182;i++)s+=l[i]==2304;assert(s);}}
 if(c>1&&!strcmp(v[1],"mode")){b0+=0x10000;put(BUFFER0_AT,&b0,8);until(FAILED,3,"display changed");assert(!strcmp(why,"Restart the game"));UNTIL(releases==1&&unmaps==2&&rate==1,3);unsigned a=flips[0];usleep(300000);assert(flips[0]>a);}
 gone=1;pthread_join(e,0);pthread_join(g,0);assert(phase==CLOSED);puts("engine OK");}
