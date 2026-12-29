#!/usr/bin/env bash
# The change in the system's shell that lets every game use 120 Hz, on a PC: the call is found, led through the routine and run.
set -e; cd "$(dirname "$0")/.."; d=$(mktemp -d); trap 'rm -rf "$d"' EXIT
sed '/#include/d;/^static int find_shell/,/^}/d' engine/src/refresh.c > "$d/part.c"
cat > "$d/t.c" <<'C'
#include "engine/src/engine.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
static uint8_t*z;static unsigned fw=0x12020000;static int held,patches;static char last[200];
static unsigned kernel_get_fw_version(void){return fw;}static int find_shell(void){return 77;}
void say(const char*f,...){va_list a;va_start(a,f);vsnprintf(last,200,f,a);va_end(a);puts(last);}
int hold(pid_t p,int on){held=on;return 1;}int peek(pid_t p,uint64_t a,void*t,size_t n){if(a>=(uint64_t)z+0x40000&&a<(uint64_t)z+0x50000)return -1;memcpy(t,(void*)a,n);return 0;}
int patch(pid_t p,uint64_t a,const void*f,size_t n){patches++;memcpy((void*)a,f,n);return 0;}int executable(pid_t p,uint64_t a,size_t n){return 1;}
int modules(pid_t p,struct module_info*m,int n){memset(m,0,2*sizeof*m);strcpy(m[0].path,"/system/common/lib/libkernel_sys.sprx");m[1].base=(uint64_t)z;m[1].size=0x200000;m[1].room=(uint64_t)z+0x1f0000;strcpy(m[1].path,"/system/vsh/SceShellCore.elf");return 2;}
#include "part.c"
static int answer;static int look(const char*t,void*b,void*c,uint32_t*i){if(i)i[0x1fc/4]=0x80000;return answer;}
typedef int(*F)(const char*,void*,void*,void*);
int main(int c,char**v){z=mmap(0,0x200000,7,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
 /* the original: push rbp; mov rax, look; call rax; pop rbp; ret */
 uint8_t o[]={0x55,0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xd0,0x5d,0xc3};uint64_t l=(uint64_t)look;memcpy(o+3,&l,8);memcpy(z+0x9000,o,sizeof o);
 int f=c>1&&!strcmp(v[1],"11");uint64_t at=0x1fff5; /* across two pieces */ for(int k=0;k<LENGTH[f];k++)z[at+k]=FORMS[f][k]<0?0x11:FORMS[f][k];
 int32_t to=0x9000-(int)(at+CALL[f]+5);memcpy(z+at+CALL[f]+1,&to,4);
 allow_120(0);assert(!patches);allow_120(1);assert(strstr(last,"allowed")&&!held&&patches==3);
 int32_t now;memcpy(&now,z+at+CALL[f]+1,4);uint8_t*s=z+at+CALL[f]+5+now;assert(s>z+0x1e0000);uint32_t info[200]={0};
 #define RUN(t,i) ((F)s)(t,0,0,i)
 assert(!RUN("PPSA28997",info)&&info[0x1fc/4]==0x80040);assert(!RUN("CUSA00001",info)&&info[0x1fc/4]==0x80000);assert(!RUN(0,info)&&!RUN("PPSA28997",0));
 answer=-5;assert(RUN("PPSA28997",info)==-5&&info[0x1fc/4]==0x80000);answer=0;
 allow_120(1);assert(patches==3);allow_120(0);assert(patches==4&&!RUN("PPSA28997",info)&&info[0x1fc/4]==0x80000);allow_120(1);assert(!RUN("PPSA28997",info)&&info[0x1fc/4]==0x80040);
 puts("refresh OK");}
C
gcc -w -fcf-protection=none -I. -I"$d" "$d/t.c" -o "$d/t" && "$d/t" && "$d/t" 11
