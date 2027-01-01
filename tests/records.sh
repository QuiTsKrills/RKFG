#!/usr/bin/env bash
# How the engine finds a game's program and libraries in the kernel's records, on a PC.
set -e; cd "$(dirname "$0")/.."; d=$(mktemp -d); trap 'rm -rf "$d"' EXIT
sed -n "/^static int in_kernel(/,/^\/\* ---- rest mode/p" engine/src/system.c | sed '$d;s/0xFFFF800000000000ULL/0x10000ULL/g' > "$d/part.c"
cat > "$d/t.c" <<'C'
#include "engine/src/engine.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static int reads;static uint64_t edge;static int kernel_copyout(intptr_t a,void*t,size_t n){reads++;assert(!((uint64_t)a>>63)||!"panic");assert(!edge||(uint64_t)a+n<=edge||(uint64_t)a>=edge+4096||!"panic: next page");memcpy(t,(void*)a,n);return 0;}
static uint64_t first;static char proc[0x400];static intptr_t kernel_get_proc(pid_t p){(void)p;return(intptr_t)proc;}
#include <stdlib.h>
#include <sys/mman.h>
static int alive=1;static int reachable(pid_t p){return alive;}double now(void){static double t;return t+=1;}
char*nid_encode(const char*n,char id[12]){snprintf(id,12,"%.11s",n);return id;}
static uint8_t page[0x4000];static uint64_t page_at;static int no_code; /* the last page of a program's constants */
int peek(pid_t p,uint64_t a,void*t,size_t n){if(!page_at||a!=page_at||n!=sizeof page)return -1;memcpy(t,page,n);return 0;}
int executable(pid_t p,uint64_t a,size_t n){return !no_code;}
#include "part.c"
int main(void){static uint64_t m[4][64];static uint64_t t[2][16];static char path[4][1024]={"/a/common/lib/libkernel.sprx","/app0/engine.prx","/app0/eboot.bin","/app0/x.prx"};
 for(int i=0;i<4;i++){m[i][0]=i<3?(uint64_t)m[i+1]:0;m[i][1]=(uint64_t)path[i];m[i][6]=i==2?GAME:0x800000000+0x10000000ull*i;m[i][7]=0x5000000;m[i][8]=0x2000000;m[i][9]=m[i][6]+0x3000000;m[i][10]=0x100000;m[i][0x148/8]=(uint64_t)t[1];}
 /* offsets as in the SDK's dynlib_obj: mapbase 0x30, eh_frame 0x108, dynsec 0x148 */
 uint64_t*g=m[2];g[0x108/8]=GAME+0x1000000;g[0x110/8]=0x20000;g[0x148/8]=(uint64_t)t[0];static struct{uint32_t n;uint32_t x;uint64_t v,s;}y[3]={{0},{1,0,0,0},{13,0,0x1234,0}};static char names[64];strcpy(names+1,"sceNothing1#A#B");strcpy(names+13+4,"x");memset(names,0,64);strcpy(names+1,"notdefined1");strcpy(names+13,"sceSomething#A#B");
 for(int i=0;i<2;i++){t[i][5]=(uint64_t)y;t[i][6]=sizeof y;t[i][7]=(uint64_t)names;t[i][8]=64;}t[0][9]=15;t[0][10]=16;t[0][11]=17;t[0][12]=18;
 static uint64_t head[64];for(int i=1;i<64;i++)head[i]=0xffff86d530e91480+i*8;head[0]=(uint64_t)m[0];first=(uint64_t)head;memcpy(proc+0x3e8,&first,8);struct module_info o[8];int n=modules(1,o,8);assert(n==4&&!strcmp(o[2].path,"/app0/eboot.bin")&&o[2].base==GAME&&o[2].room==GAME+0x1020000&&!o[1].room&&o[2].data==GAME+0x3000000);
 assert(o[2].symbols==(uint64_t)y&&o[2].symbols_size==sizeof y&&o[2].names_size==64&&o[2].jumps[0]==15&&o[2].jumps_size[0]==16&&o[2].jumps[1]==17&&o[2].jumps_size[1]==18);
 const uint64_t unwind=(GAME+0x1020000-0x40-0x1900)&~15ull;assert(code_room(1,&o[2],0x1900)==unwind); /* the page cannot be read */
 o[2].virtual_base=GAME+0x3000000;page_at=GAME+0x3000000-0x4000;assert(code_room(1,&o[2],0x1900)==unwind); /* not loaded yet: all zeros */
 page[0]=1;assert(code_room(1,&o[2],0x1900)==GAME+0x3000000-0x1900);page[0x4000-0x1900-0x101]=1;assert(code_room(1,&o[2],0x1900)==GAME+0x3000000-0x1900); /* behind the constants */
 page[0x4000-0x1900-0x80]=1;assert(code_room(1,&o[2],0x1900)==unwind);no_code=1;assert(!code_room(1,&o[2],0x1900));no_code=0; /* too little room; nowhere */
 int was=reads;assert(modules(1,o,8)==4&&reads-was==2+4);/* only the links are read again */
 assert(symbol(1,"libkernel.sprx","sceSomethin")==0x800000000+0x1234&&!symbol(1,"libkernel.sprx","notdefined1")&&!symbol(1,"libmissing.sprx","sceSomethin"));was=reads;assert(symbol(1,"libkernel.sprx","sceSomethin")&&reads==was);
 /* an unfinished record is left alone and read again later; a path at the end of a page */
 static uint64_t late[64];late[1]=(uint64_t)path[0];late[6]=0x900000000;late[7]=0x100000;m[3][0]=(uint64_t)late;assert(modules(1,o,8)==4);late[0x148/8]=(uint64_t)t[1];
 char*g2=mmap(0,8192,3,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);strcpy(g2+4096-12,"/app0/y.prx");late[1]=(uint64_t)g2+4096-12;edge=(uint64_t)g2+4096;assert(modules(1,o,8)==5&&!strcmp(o[4].path,"/app0/y.prx"));
 alive=0;was=reads;assert(modules(1,o,8)==0&&reads==was);puts("records OK");}
C
gcc -w -I. -I"$d" "$d/t.c" -o "$d/t" && "$d/t"
