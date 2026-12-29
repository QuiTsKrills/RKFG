#!/usr/bin/env bash
# Writing into a game and reading it back, with the engine's own functions and the real size of the hooks.
set -e; cd "$(dirname "$0")/.."; d=$(mktemp -d); trap 'rm -rf "$d"' EXIT
sed -n '/^int peek(/,/^int executable(/p' engine/src/system.c | sed '$d' > "$d/part.c"
cat > "$d/t.c" <<'C'
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include "out/engine/any_code.h"
static uint8_t mem[0x20000];static int stuck=-1;
static int reachable(pid_t p){return 1;}
static int kernel_proc_copyout(pid_t p,intptr_t a,void*t,size_t n){memcpy(t,mem+a,n);return 0;}
static int kernel_proc_copyin(pid_t p,const void*f,intptr_t a,size_t n){assert((a&0xfff)+n<=0x1000);memcpy(mem+a,f,n);if(stuck>=a&&stuck<a+(intptr_t)n)mem[stuck]^=1;return 0;}
static int kernel_get_vmem_protection(pid_t p,intptr_t a,size_t n){return 5;}static int kernel_mprotect(pid_t p,intptr_t a,size_t n,int m){return 0;}
#include "part.c"
int main(void){static uint8_t big[0x10000];for(size_t i=0;i<sizeof big;i++)big[i]=(uint8_t)(i*7+(i>>8));
 assert(!patch(1,0x1230,ANY_CODE,sizeof ANY_CODE)&&!memcmp(mem+0x1230,ANY_CODE,sizeof ANY_CODE));assert(!patch(1,0x123,big,sizeof big));assert(!patch(1,8,big,1));
 stuck=0x1230+(int)sizeof ANY_CODE-1;assert(patch(1,0x1230,ANY_CODE,sizeof ANY_CODE)==-1);printf("patch OK, hooks of %zu bytes\n",sizeof ANY_CODE);}
C
gcc -w -I. -I"$d" "$d/t.c" -o "$d/t" && "$d/t"
