// The engine in games it knows nothing of, against a stand-in game. any <lsfg4.bin> <mode>
#define _GNU_SOURCE
#include "engine/src/engine.h"
#include "engine/src/any.h"
#include "engine/src/lsfg.h"
#include <assert.h>
double fabs(double);
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
struct wish wish={.on=1,.percent=0,.current=1,.queue=2,.fsr=2,.most=2};char game_title[16]="PPSA00001";
static pthread_mutex_t drawing=PTHREAD_MUTEX_INITIALIZER;static volatile int phase,gone;static volatile unsigned g10,a10;static char why[200];
void say(const char*f,...){va_list a;va_start(a,f);printf("  ");vprintf(f,a);puts("");va_end(a);fflush(stdout);}
void report(enum phase p,const char*w){phase=p;snprintf(why,sizeof why,"%s",w?w:"");}static int least;void lowest(int f){least=f;}void rates(unsigned a,unsigned b,int u){(void)u;g10=a;a10=b;}
double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}void nap(unsigned ms){usleep(ms*1000);}
enum life game_life(pid_t p){(void)p;return gone?GONE:ALIVE;}int hold(pid_t p,int on){(void)p;if(on)pthread_mutex_lock(&drawing);else pthread_mutex_unlock(&drawing);return 1;}
int peek(pid_t p,uint64_t a,void*t,size_t n){(void)p;if(gone)return -1;memcpy(t,(void*)a,n);return 0;}int poke(pid_t p,uint64_t a,const void*f,size_t n){(void)p;if(gone)return -1;memcpy((void*)a,f,n);__sync_synchronize();return 0;}
static volatile int hooked;int patch(pid_t p,uint64_t a,const void*f,size_t n){if(n>1000)hooked=1;return poke(p,a,f,n);}int executable(pid_t p,uint64_t a,size_t n){(void)p;(void)a;(void)n;return 1;}int console_awake(void){return 1;}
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
// the memory in pieces of 2 MB: 1 the game's or the system's, 2 ours
static int early;static uint64_t pic_at;static uint8_t mem[6144];static int hole(int a,int b,int n){for(int i=a,k=0;i<b;i++){k=mem[i]?0:k+1;if(k==n)return i-n+1;}return -1;}static int ours_n(void){int n=0;for(int i=0;i<6144;i++)n+=mem[i]==2;return n;}
static void only(uint64_t n){memset(mem,1,sizeof mem);memset(mem+100,0,n>>21);}
static int alloc(int64_t a,int64_t b,uint64_t n,uint64_t al,int type,int64_t*o){(void)al;(void)a;assert(type==12&&b<=0x300000000&&!(n&0x1fffff)&&(n==ANY_BLOCK||n==ANY_PICTURE||n==any_picture(w0,h0)));const int at=full?-1:hole((a+0x1fffff)>>21,b>>21,n>>21);if(at<0)return(int)0x80020023;memset(mem+at,2,n>>21);*o=(int64_t)at<<21;return 0;}
static int flexed;static int map(void**to,uint64_t n,int pr,int f,int64_t ph,uint64_t al){(void)f;(void)ph;(void)al;assert(pr==0x33);static uint64_t next=0x10a0000000;const uint64_t at=n==ANY_BLOCK?flexed?0x1094000000:(uint64_t)gpu==0x1090000000?0x1098000000:0x1090000000:next;if(n!=ANY_BLOCK)next+=0x4000000;uint8_t*g=mmap((void*)at,n,3,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);assert(g!=MAP_FAILED);if(n==ANY_BLOCK)gpu=g;else if(!pic_at)pic_at=at;*to=g;return 0;}
static int flexible(void**to,uint64_t n,int pr,int f){(void)f;assert(n==ANY_BLOCK);if(full)return(int)0x80020023;flexed=1;gpu=0;return map(to,n,pr,0,0,0);}
static int release(int64_t p,uint64_t n){for(uint64_t i=p>>21;i<(p+n)>>21;i++){assert(mem[i]==2);mem[i]=0;}return 0;}static void*mm(void*a,uint64_t n,int p,int f,int fd,int64_t o){(void)f;(void)fd;(void)o;return mmap(a,n,p,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);}static int slp(unsigned u){usleep(u);return 0;}
static int registerb(int h,int set,int start,uint64_t(*b)[4],int n,uint64_t*at,int cat,void*o){(void)o;assert(h==7&&cat==0&&set<8);if(refuse&&n>buffers_n)return(int)0x80290001;reg[set].n=n;reg[set].start=start;for(int i=0;i<n;i++)reg[set].at[i]=b[i][0];memcpy(reg[set].attr,at,80);return 0;}
static int room,no_flexible;static int flexible_left(uint64_t*n){*n=no_flexible?1<<20:448ull<<20;return 0;}static uint64_t wants;static int unregisterb(void*a,uint64_t n){given++;return munmap(a,n);}
static int allocmain(uint64_t n,uint64_t al,int t,int64_t*o){(void)n;(void)al;(void)t;*o=0;if(!wants)return 0;const int at=hole(0,6144,wants>>21);if(at<0)return(int)0x80020023;memset(mem+at,1,wants>>21);*o=(int64_t)at<<21;return 0;}static int allocgame(int64_t a,int64_t b,uint64_t n,uint64_t al,int t,int64_t*o){(void)a;(void)b;return allocmain(n,al,t,o);}static int available(int64_t a,int64_t b,uint64_t c,int64_t*d,uint64_t*e){(void)a;(void)b;(void)c;int best=0,where=0;for(int i=0,k=0;i<6144;i++){k=mem[i]?0:k+1;if(k>best){best=k;where=i-k+1;}}*d=(int64_t)where<<21;*e=(uint64_t)best<<21;return 0;}
struct list{uint32_t*bottom,*top,*up,*down;uint64_t grow,context;};
static int last_extra=-1,last_flip=-1,stalls;static uint32_t safe(uint32_t**w,uint32_t n,uint32_t z,uint32_t h,int i){assert(n==32&&!z&&h==7&&i>=buffers_n&&i<buffers_n+ANY_EXTRAS);assert(i!=last_flip||!"waits for a picture that only leaves after this");for(int k=0;k<32;k++)(*w)[k]=0xaaaa0000+k;stalls+=i==last_extra;*w+=32;return 0;}
#define FLIP 0xF11F0000u
static void*dcbflip(struct list*l,int h,int i,unsigned m,int64_t a){assert(h==7&&i<16&&a==1234);(void)m;*l->up++=FLIP|i;l->up+=5;return l;}
static int cpuflip(int h,int i,unsigned m,int64_t a){assert(h==7&&a==1234);(void)m;flips[i]++;last_flip=i;return 0;}
static int setrate(int h,int r){assert(h==7);rate=r;return 0;}
static int pending(int h,uint64_t*s){(void)h;memset(s,0,64);return 0;}static int vblank(int h,uint64_t*s){(void)h;s[0]=vb;return 0;}
static int asks,no_120,twice;static int offers(int h,unsigned m,void*a,void*b,void*c){(void)h;(void)m;(void)a;(void)b;(void)c;asks++;return no_120?0:1;}static int output(int h,unsigned m,void*a,void*b,void*c){(void)h;(void)m;(void)a;(void)b;(void)c;(void)0;if(m==15)hz=120;else hz=60;return 0;}
static uint64_t code_of_output(void);static int home;static int sysstatus(uint8_t*t){t[5]=home;return 0;}
static volatile int state_bad;static uint64_t pic[8];static int newest=-1,before=-1,frames_checked,extra_at=-1;
// what the GPU would do: walks a buffer, checks which pictures the list reads, counts flips
static struct any*shared(void){static struct any*a;for(uint64_t p=GAME+0x17fff0;!a&&p>GAME+0x170000;p-=16)if(*(uint64_t*)p==ANY_MAGIC)a=(struct any*)p;return a; /* from behind: the code before it has the number too */}
// a game that draws a small picture into its large one: which frame each of our pictures holds (below 0: one added before it)
static volatile int part_on,small_shown,frame_no;static int holds[ANY_EXTRAS];
static int ours_in(const uint32_t*t,unsigned n,int*to){int k=0;for(unsigned j=0;j<n/4;j+=8)for(int e=0;e<reg[0].n-buffers_n;e++)if(t[j]==(uint32_t)(reg[0].at[buffers_n+e]>>8)&&(t[j+1]&0xff)==(reg[0].at[buffers_n+e]>>40)&&t[j+2]&&k<4)to[k++]=e;return k;}
static void large_runs(struct any*s,const uint32_t*w,uint32_t n,uint32_t start,int shown,const int*flip,int flips_n){int found=0,most_=0;for(int round=0;round<2;round++){const int E=s->sets[0].extras;
 if(start==~0u){small_shown++;return;}
 for(int q=0;q<ANY_PLANS*2&&!found;q++){const struct any_list*l=&s->list[q/2][q&1];if(!l->words||start+l->words>n||(round&&l->spots!=most_))continue;int fits=1;for(int k=0;k<l->spots;k++){const uint32_t most=l->nth[k]==NTH_USED?buffers_n:l->nth[k]==NTH_LARGE?E*buffers_n:E*E*(l->nth[k]?E:1),v=w[start+l->at[k]];fits&=v>=l->base[k]&&v<l->base[k]+l->size[k]*most;for(int z=1,go=0;z<11;z++){go|=w[start+l->at[k]+z]==0xc0031500u;if(z==10)fits&=go;}}if(!fits)continue;if(!round){/* a shorter list begins alike */if(l->spots>most_)most_=l->spots;continue;}found=1;
  int e[4]={0};for(int k=0;k<l->spots;k++){const uint32_t*t=(uint32_t*)(0x1000000000ull|w[start+l->at[k]]);const int c=ours_in(t,l->size[k],e);int game=0;for(unsigned j=0;j<l->size[k]/4;j+=8)for(int b=0;b<buffers_n;b++)if(t[j]==(uint32_t)(pic[b]>>8)&&(t[j+1]&0xff)==(pic[b]>>40)&&t[j+2]){game++;if(b!=newest)state_bad++;}
   if(l->nth[k]==NTH_USED){if(!game||c)state_bad++;}
   else if(l->nth[k]==NTH_LARGE){if(game!=1||c!=1||e[0]+buffers_n==shown)state_bad++;holds[e[0]]=frame_no;}
   else if(l->nth[k]&&c<3){/* LSFG's own last step, of no use */const int o=c?e[c-1]:0;if(game||!c||holds[o]==frame_no||holds[o]==frame_no-1||o+buffers_n==shown)state_bad++;else holds[o]=0;}
   else if(l->nth[k]){if(game||c!=3||holds[e[0]]!=frame_no-1||holds[e[1]]!=frame_no||e[2]==e[0]||e[2]==e[1]||e[2]+buffers_n==shown)state_bad++;else holds[e[2]]=-frame_no;frames_checked++;}
   else{if(game||c<1)state_bad++;for(int i=0;i<c;i++)if(holds[e[i]]!=frame_no&&holds[e[i]]!=frame_no-1)state_bad++;}}}
 }if(!found)state_bad++;for(int i=0;i<flips_n;i++){const int b=flip[i]-buffers_n;if(b<0){if(i==flips_n-1)small_shown++;}else if(holds[b]!=(i==flips_n-1?frame_no:-frame_no)&&!(i<flips_n-1&&holds[b]==frame_no-1))state_bad++;}}
static void gpu_runs(const uint32_t*w,uint32_t n){int flip_[16],flips_n=0;struct any*s=shared();uint32_t start=~0u;const int shown=last_flip>=buffers_n?last_flip:-1;for(uint32_t i=0;i<n;i++){if(w[i]==0xaaaa001f)start=i+1;if((w[i]&0xffff0000u)==FLIP){int b=w[i]&15;seen_flip(b);last_flip=b;flips[b]++;if(b>=buffers_n)extra_at=1,last_extra=b;if(flips_n<16)flip_[flips_n++]=b;}}
 if(s&&s->as_small&&start!=~0u&&s->off_used){uint8_t*u=(uint8_t*)(s->va+s->off_used);for(int y=0;y<17;y++)for(int x=0;x<30;x++)if(!part_on||(part_on==1?x<15&&y<9:x>=7&&x<=22&&y>=4&&y<=12))u[y*256+x]=255;}
 if(s&&s->large&&flips_n){large_runs(s,w,n,start,shown,flip_,flips_n);return;}
 if(start==~0u)return;for(int q=0;q<ANY_PLANS*2;q++){const struct any_list*l=&s->list[q/2][q&1];if(!l->words||start+l->words>n||w[start+l->at[0]]<l->base[0]||w[start+l->at[0]]>=l->base[0]+l->size[0]*buffers_n*buffers_n*(l->nth[0]?ANY_EXTRAS:1))continue;
  {int fits=1;for(int k=0;k<l->spots;k++)fits&=w[start+l->at[k]]>=l->base[k]&&w[start+l->at[k]]<l->base[k]+l->size[k]*buffers_n*buffers_n*(l->nth[k]?ANY_EXTRAS:1);if(!fits||l->spots>ANY_SPOTS||l->spots<1)continue;}if(shown>=0&&reg[0].n>buffers_n+1&&reg[0].at[shown])for(int k=0;k<l->spots;k++)if(l->nth[k]){const uint32_t*t=(uint32_t*)(0x1000000000ull|w[start+l->at[k]]);for(unsigned j=0;j<l->size[k]/4;j+=8)if(t[j]==(uint32_t)(reg[0].at[shown]>>8)&&(t[j+1]&0xff)==(reg[0].at[shown]>>40)&&t[j+2]&&wish.most==2)state_bad+=100;}int newer=0,older=0;for(int k=0;k<l->spots;k++){{int go=0;for(int q=1;q<10;q++)go|=w[start+l->at[k]+q]==0xc0031500u;assert(go);}const uint32_t*t=(uint32_t*)(0x1000000000ull|w[start+l->at[k]]);for(unsigned j=0;j<l->size[k]/4;j+=8)for(int b=0;b<buffers_n;b++)if(t[j]==(uint32_t)(pic[b]>>8)&&(t[j+1]&0xff)==(pic[b]>>40)&&t[j+2]){frames_checked++;if(b==newest)newer++;else if(b==before)older++;else state_bad++;}}
  if(before>=0&&(newer<(q>1?2:1)||(q>1&&older<1)))state_bad++;}}
static int submit(const struct{const uint32_t*w;uint32_t n,z;}*d){assert(!d->z&&d->n&&d->n<=0x10000);if((uint64_t)d->w>=(uint64_t)gpu&&(uint64_t)d->w<(uint64_t)gpu+0x5000000)own_seen++;gpu_runs(d->w,d->n);return 0;}
static int same(int h,uint32_t*p){(void)p;assert(h==7);return 0;}
static int late,pooled,quits;static const int POOL_AT[]={0x1002,0x52337,0x9f008};
uint64_t symbol(pid_t p,const char*lib,const char*n){(void)p;if(!late&&(!hooked||(pooled||quits)&&!lib_there)&&!strcmp(lib,"libSceVideoOut.sprx"))return 0;static const struct{const char*n;void*f;}T[]={{"sceKernelGetDirectMemorySize",total},{"sceVideoOutGetOutputStatus",same},{"sceVideoOutGetOutputStatusWithVrr",same},{"sceVideoOutGetResolutionStatus",same},{"sceVideoOutRegisterBuffers2",registerb},{"sceAgcDcbSetFlip",dcbflip},{"sceVideoOutSubmitFlip",cpuflip},{"sceAgcDriverSubmitDcb",submit},{"sceVideoOutSetFlipRate",setrate},{"sceKernelAllocateDirectMemory",alloc},{"sceKernelMapDirectMemory",map},{"sceKernelReleaseDirectMemory",release},{"mmap",mm},{"sceKernelUsleep",slp},{"sceAgcDriverWaitUntilSafeForRendering",safe},{"sceVideoOutGetFlipStatus",pending},{"sceVideoOutGetVblankStatus",vblank},{"sceVideoOutIsOutputSupported",offers},{"sceVideoOutConfigureOutput",output},{"sceKernelMapFlexibleMemory",flexible},{"sceKernelAvailableFlexibleMemorySize",flexible_left},{"sceKernelMunmap",unregisterb},{"sceKernelAllocateMainDirectMemory",allocmain},{"sceKernelAvailableDirectMemorySize",available},{"sceSystemServiceGetStatus",sysstatus}};for(unsigned i=0;i<sizeof T/sizeof*T;i++)if(!strcmp(n,T[i].n))return(uint64_t)T[i].f;assert(!"symbol");}
// the game: its imports lie in its data
#define SLOT(i) (*(uint64_t*)((i)?LIB+0x110000+8*(i):GAME+0x210000))
static uint32_t words[0x20000];static volatile int fps=30,again,shuffle;static volatile uint64_t memory_seen;
static void setup(int set){uint64_t b[8][4]={{0}},at[10]={0};for(int i=0;i<buffers_n;i++)b[i][0]=pic[i]=0x1020000000ull+(uint64_t)(i+4*set)*0x2000000;((uint32_t*)at)[3]=w0;((uint32_t*)at)[4]=h0;at[4]=fp?0xc001000000000000ull:set?0x8100070422000000ull:0x8000000022000000ull;((int(*)(int,int,int,void*,int,void*,int,void*))SLOT(1))(7,set,0,b,buffers_n,at,0,0);}
static void*play(void*x){(void)x;if(lib_late){sleep(2);lib_there=1;usleep(200000);}if(!late)usleep(300000);pthread_mutex_lock(&drawing);memory_seen=((uint64_t(*)(void))SLOT(0))();if(quits){gone=1;pthread_mutex_unlock(&drawing);return 0;}{int64_t o;assert(!((int(*)(uint64_t,uint64_t,int,int64_t*))SLOT(6))(wants?wants:1,1,0,&o)||tight&&late);}setup(0);
 if(pooled){uint64_t v,u;memcpy(&v,(void*)(GAME+POOL_AT[0]),8);for(int i=1;i<3;i++){memcpy(&u,(void*)(GAME+POOL_AT[i]),8);assert(u==v);}assert(v==(pooled==2?6044ull:pooled==3?6000ull:6236ull)<<20);/* the pool comes last, by a call nobody sees */const int at=hole(0,6144,v>>21);if(at<0){printf("the game crashes\n");gone=1;pthread_mutex_unlock(&drawing);return 0;}memset(mem+at,1,v>>21);}
 ((int(*)(int,int))SLOT(5))(7,1);pthread_mutex_unlock(&drawing);
 int k=0;double due=now();while(!gone){pthread_mutex_lock(&drawing);if(again){again=0;setup(0);k=0;newest=before=-1;}
  before=newest;newest=k;frame_no++;struct list l={words,words+0x20000,words+16,small_buffer?words+136:words+0x1ff00,0,0};
  if(cpu){((int(*)(int,int,unsigned,int64_t))SLOT(3))(7,k,1,1234);}
  else{((void*(*)(void*,int,int,unsigned,int64_t))(SLOT(2)==LIB+0x500?(uint64_t)dcbflip:SLOT(2)))(&l,7,k,1,1234);struct{const uint32_t*w;uint32_t n,z;}d={words,(uint32_t)(l.up-words),0};((int(*)(void*))SLOT(4))(&d);memset(words,0,4*0x8000);}
  if(shuffle&&buffers_n>2){int n;do n=rand()%buffers_n;while(n==k);k=n;}else k=(k+1)%buffers_n;
  pthread_mutex_unlock(&drawing);due+=1./(twice&&hz==120?2*fps:fps);double t=now();if(t<due)usleep((due-t)*1e6);else due=t;}return 0;}
static void*screen(void*x){(void)x;double due=now();while(!gone){due+=1./hz;const double t=now();if(t<due)usleep((due-t)*1e6);vb++;}return 0;}
static void*engine(void*x){(void)x;any_session(77);return 0;}
#include "any_code.h"
static uint64_t code_of_output(void){return (uint64_t)shared()-((sizeof ANY_CODE+15)&~15u)+ANY_OUTPUT;}
#define UNTIL(c,s) do{const double t=now();while(!(c)){if(now()-t>s){printf("line %d: %s; phase %d %s, %u + %u\n",__LINE__,#c,phase,why,g10,a10);abort();}usleep(10000);}}while(0)
uint64_t code_room(pid_t p,const struct module_info*m,size_t n){(void)p;return m->room?(m->room-0x40-n)&~15ull:0;}
int main(int c,char**v){assert(c>2);const char*m=v[2];w0=3840;h0=2160;{FILE*f=fopen(v[1],"rb"),*o=fopen(LSFG_FILE,"wb");static char b[LSFG_MOST];size_t n=fread(b,1,sizeof b,f);fwrite(b,1,n,o);fclose(o);fclose(f);}
 assert(mmap((void*)GAME,0x400000,7,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)==(void*)GAME);const char*N[]={"sceKernelGetDirectMemorySize","sceVideoOutRegisterBuffers2","sceAgcDcbSetFlip","sceVideoOutSubmitFlip","sceAgcDriverSubmitDcb","sceVideoOutSetFlipRate","sceKernelAllocateMainDirectMemory"};assert(mmap((void*)LIB,0x200000,7,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)==(void*)LIB);for(int i=0;i<7;i++)SLOT(i)=i==2?LIB+0x500:symbol(0,"",N[i]);if(!strcmp(m,"library"))lib_there=0,lib_late=1;
 #define M(x) !strcmp(m,x)
 if(M("small"))small_buffer=1;if(M("cpu"))cpu=1;if(M("two")){buffers_n=2;w0=2560;h0=1440;}if(M("fast"))fps=60,no_120=1;if(M("full"))full=1;if(M("fp"))fp=1;if(M("odd")){w0=3200;h0=1800;}if(M("hd")){w0=1280;h0=720;wish.fsr=0;}if(M("sd")){w0=960;h0=540;wish.fsr=1;}if(!strncmp(m,"fsr",3))wish.fsr=1;if(!strncmp(m,"net",3)){wish.fsr=0;wish.percent=50;}if(M("nettwo")){buffers_n=2;w0=1920;h0=1080;}
 if(M("adaptnet")){fps=60;wish.fsr=0;wish.most=4;wish.goal=120;}if(M("adapt")||M("few")){fps=60;wish.fsr=1;wish.most=4;wish.goal=120;}if(M("sag")){fps=60;wish.fsr=1;}if(M("adaptlsfg")){fps=60;wish.most=4;wish.goal=120;}if(M("few"))only(ANY_BLOCK+ANY_PICTURE+0x200000);if(M("lock")||M("locknet")){twice=1;wish.fsr=M("lock");wish.most=4;}if(M("climb"))wish.fsr=1;
 if(M("fsrodd")){w0=3200;h0=1800;}if(M("fsrtwo"))buffers_n=2;if(M("lost")||M("force")||M("known"))fps=60,wish.force=1;if(M("known")){FILE*k=fopen(DIR "/engine.60-PPSA00001","w");fclose(k);}if(M("split"))only(ANY_PICTURE+0x200000);if(M("tight"))tight=1,wants=total();if(M("nook")){room=no_flexible=1;wants=total()-ANY_BLOCK-ANY_PICTURE-0x600000;wish.most=3;wish.fsr=1;fps=30;twice=1;}if(M("room")){room=1;wants=total()-0x4000000;wish.most=3;wish.fsr=1;fps=30;twice=1;}if(M("refuse"))refuse=1;if(M("late"))late=1;if(M("ps4"))strcpy(game_title,"CUSA00001");if(M("shuffle"))shuffle=1;if(!strncmp(m,"part",4)){wish.percent=50;part_on=1;wish.fsr=M("partnet")?0:M("partlsfg")?2:1;wish.most=M("part4")?4:2;}
 if(M("quit"))quits=lib_late=1,lib_there=0;if(!strncmp(m,"pool",4)||M("greedy")){const uint64_t v=(M("pool3")?6000ull:6236ull)<<20,odd=5ull<<30,flag=1ull<<33;if(M("greedy"))wants=total()-0x200000;else{pooled=M("pool")||M("pool0")?1:m[4]-48;lib_late=1;lib_there=0;wants=total()-v-(8<<20);for(int i=0;i<3;i++){if(i<2)memcpy((char*)GAME+POOL_AT[i]-2,i?"\x49\xb9":"\x48\xb8",2);memcpy((char*)GAME+POOL_AT[i],&v,8);}}memcpy((char*)GAME+0x3000,"\x48\xbf",2);memcpy((char*)GAME+0x3002,&odd,8);memcpy((char*)GAME+0x4000,"\x48\xbf",2);memcpy((char*)GAME+0x4002,&flag,8);}
 pthread_t e,g,s;if(!late)pthread_create(&e,0,engine,0);pthread_create(&g,0,play,0);if(late){sleep(1);pthread_create(&e,0,engine,0);}pthread_create(&s,0,screen,0);
 const char*no=!strcmp(m,"full")||!strcmp(m,"tight")?"Not enough memory in this game":!strcmp(m,"fp")||!strcmp(m,"refuse")?"Not supported in this game":!strcmp(m,"odd")?"Needs 4K, 1440p or 1080p":!strcmp(m,"ps4")?"PS4 games are not supported":M("greedy")||M("pool")||M("pool3")?"Restart the game once":0;
 if(quits||M("pool0")){UNTIL(gone,30);sleep(1);}else if(late)UNTIL(phase==LATE,30);else if(no){UNTIL(phase==FAILED&&!strcmp(why,no),30);unsigned a=flips[0];usleep(500000);assert(flips[0]>a);}
 else{if(M("fast")){UNTIL(phase==FAST,60);assert(asks&&hz==60);no_120=0;}
  UNTIL(phase==RUNNING&&a10>250,60);assert(memory_seen==0x300000000-(M("split")?ANY_PICTURE:(M("few")?1:wish.percent?5:4)*ANY_PICTURE+ANY_BLOCK)&&flexed==(M("split")||M("room")));if(!strncmp(m,"net",3)){struct any*q=shared();uint32_t st[10]={2,2},sz[12]={3840,2160,3840,2160};uint32_t*in[2]={st,sz};int(*f)(int,uint32_t*)=(void*)(code_of_output()-ANY_OUTPUT+ANY_STATUS);assert(!f(7,st)&&st[0]==1&&st[1]==2);f=(void*)(code_of_output()-ANY_OUTPUT+ANY_SIZE);assert(!f(7,sz)&&sz[0]==1920&&sz[3]==1080&&q->asked_size==2);}assert(!state_bad&&frames_checked>20&&extra_at==1);unsigned own0=0;for(int i=0;i<buffers_n;i++)own0+=flips[i];const unsigned r0=shared()->calls,x0=shared()->added;sleep(2);const unsigned r=shared()->calls-r0,x2=shared()->added-x0;{unsigned own1=0;for(int i=0;i<buffers_n;i++)own1+=flips[i];const int copied=!small_buffer&&!M("split")&&!M("few")&&!M("room")&&!M("nook");printf("%s: the game's own buffers on the screen: %u times\n",m,own1-own0);assert(copied?own1==own0:own1>own0);}printf("%s: %u + %u flips in 2 s\n",m,r,x2);assert((wish.most>2||abs((int)r-2*fps)<9&&abs((int)r-(int)x2)<9)&&rate==0);if(M("force")||M("known")){assert(hz==120&&shared()->force);if(M("force"))assert(asks==1);{struct any*q=shared();assert(!((int(*)(int,unsigned,void*,void*,void*))(q->fn_output?code_of_output():0))(7,1,0,0,0)&&hz==120&&q->mode_calls==1);}wish.on=0;UNTIL(phase==PAUSED&&!a10&&rate==1,5);}else assert(1);if(wish.most==2){printf("%s: waits for a picture still shown: %d\n",m,stalls);assert(M("split")?stalls>50:small_buffer||stalls<3);}if(small_buffer||cpu)assert(own_seen>50);else assert(!own_seen);
  assert(reg[0].n==buffers_n+(M("few")||M("split")?1:M("room")?2:M("nook")?1:wish.percent?5:4)&&reg[0].at[buffers_n]==pic_at&&(M("room")||M("nook")?given>0:!given));
  if(!strcmp(m,"lost")){hz=60;UNTIL(phase!=RUNNING,15);UNTIL(phase==RUNNING&&a10>550&&hz==120,40);}
  if(!strcmp(m,"fsr")){wish.fsr=2;UNTIL(phase==LOADING,5);UNTIL(phase==RUNNING&&a10>250,40);wish.fsr=1;UNTIL(phase==LOADING,5);UNTIL(phase==RUNNING&&a10>250,40);assert(!state_bad);}
  // what is shown in three seconds: the game's pictures and all, each second
  #define SHOWN(what) unsigned a=distinct,b=shown_n,c0=shared()->calls;const double t0=now();sleep(4);const double d=now()-t0;const unsigned c1=shared()->calls;const double got=(distinct-a)/d,all=(shown_n-b)/d,own=(c1-c0)/d;printf("%s: %s %d FPS, up to %dx: %.1f own, %.1f pictures, %.1f refreshes\n",m,what,fps,wish.most,own,got,all);
  if(!strncmp(m,"part",4)){const int turns=M("part")?3:1;for(int z=0;z<turns;z++){UNTIL(shared()->large,30);UNTIL(phase==RUNNING&&a10>250,30);sleep(3);const int A=small_shown,B=state_bad;{SHOWN("made large")assert(small_shown==A&&state_bad==B&&got>own*(wish.most>2&&hz==120?3.8:1.9));}if(z<turns-1){part_on=z?1:2;sleep(9);}}
   wish.on=0;UNTIL(phase==PAUSED&&!a10,5);sleep(2);{const int A=small_shown,B=state_bad;SHOWN("alone")assert(small_shown==A&&state_bad==B);}
   part_on=0;UNTIL(!shared()->large&&shared()->lists_for==shared()->display,20);sleep(3);assert(!shared()->large);wish.on=1;UNTIL(phase==RUNNING&&a10>250,20);const int B=state_bad;sleep(3);assert(state_bad==B&&!B);}
  if(M("lock")||M("locknet")){UNTIL(hz==120&&phase==RUNNING&&a10>850,60);for(wish.most=4;wish.most>1;wish.most--){sleep(3);SHOWN("locked")assert(fabs(own-30)<1.2&&fabs(got-30*wish.most)<4&&all>55&&all<124);}
    wish.on=0;UNTIL(phase==PAUSED&&!a10,5);sleep(2);SHOWN("alone")assert(own<32);assert(!state_bad&&least==30);}
  if(M("climb")){UNTIL(phase==RUNNING&&g10<320&&a10>250,40);fps=60;UNTIL(hz==120&&g10>570&&a10>570,60);sleep(15);SHOWN("after loading")assert(own>57&&got>113&&!state_bad&&least==60);}
  if(M("sag")){UNTIL(g10>570&&a10>550,40);fps=47;sleep(12);{SHOWN("slower")assert(fabs(own-47)<2.5&&fabs(got-94)<5);}fps=60;UNTIL(g10>570,40);sleep(4);{SHOWN("again")assert(own>57&&got>113&&!state_bad);}}
  // the goals: the game is held to a half, a third or a fourth of it, whichever it can do; then always so many pictures
  if(!strncmp(m,"adapt",5)||M("few")){const int top=M("few")?2:4;for(int f=0;f<4;f++){fps=(int[]){60,50,41,34}[f];sleep(12);
    for(int turn=0;turn<3;turn++){wish.goal=120-30*turn;wish.most=wish.goal/30;int k=1;const int most=wish.most<top?wish.most:top;while(k<most&&wish.goal/k>30&&wish.goal/(double)k>fps*1.06)k++;double o=wish.goal/(double)k;if(o>30&&o>fps*1.06)o=fps;
      for(int z=0;;z++){sleep(3);SHOWN("goal")printf("   goal %d: %.0f x %d\n",wish.goal,o,k);if(fabs(own-o)<2.5&&fabs(got-o*k)<7&&all<124)break;assert(z<5);}}
    wish.goal=0;for(wish.most=4;wish.most>1;wish.most--){const int n=wish.most<top?wish.most:top;const double o=fps<120./n?fps==41&&n>2?40:fps:120./n,want=fps==50&&n==2?100:o*n;
      for(int z=0;;z++){sleep(3);SHOWN("always")if(fabs(own-o)<2.5&&fabs(got-want)<7&&all<124)break;assert(z<5);}}
    wish.most=4;wish.goal=120;}
   assert(!state_bad);}
  if(!strcmp(m,"three")){again=1;UNTIL(phase==LOADING,5);UNTIL(phase==RUNNING&&a10>250,40);assert(!state_bad);home=1;UNTIL(phase==HOME,4);home=0;UNTIL(phase==RUNNING&&a10>250,10);wish.on=0;UNTIL(phase==PAUSED&&!a10&&rate==1,5);wish.on=1;UNTIL(phase==RUNNING&&a10>250,15);wish.fsr=0;UNTIL(phase==LOADING,5);UNTIL(phase==RUNNING&&a10>250,40);assert(!state_bad);}
 }
 gone=1;pthread_join(e,0);pthread_join(g,0);pthread_join(s,0);printf("any %s OK\n",m);}
