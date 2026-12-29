#!/usr/bin/env bash
# Builds the frame generation engine: the hooks that run in the game, then the program that puts them there.
set -euo pipefail
cd "$(dirname "$0")"
sdk="${PS5_PAYLOAD_SDK:?Set PS5_PAYLOAD_SDK}"; out="$(cd .. && pwd)/out/engine"; mkdir -p "$out"
tool(){ command -v "$1" || command -v "$1-19"; }
id=$(cat src/* data/* | sha256sum | cut -c1-12)
"$(tool clang)" --target=x86_64-unknown-none-elf -O2 -ffreestanding -fno-builtin -fno-stack-protector -fno-asynchronous-unwind-tables -fno-jump-tables -fPIC -mno-red-zone -mgeneral-regs-only -Wall -Wextra -Werror -c src/hooks.c -o "$out/hooks.o"
"$(tool ld.lld)" -T src/hooks.ld -e hook_flip -o "$out/hooks.elf" "$out/hooks.o"
"$(tool llvm-objcopy)" -O binary -j .text "$out/hooks.elf" "$out/hooks.bin"
"$(tool llvm-nm)" "$out/hooks.elf" > "$out/hooks.txt"; "$(tool llvm-size)" -A "$out/hooks.elf" >> "$out/hooks.txt"
python3 -I - "$out" <<'PY'
import re,sys;d=sys.argv[1];t=open(d+'/hooks.txt').read();b=open(d+'/hooks.bin','rb').read()
at={n:int(re.search(r'^(\w+) T '+n+'$',t,re.M)[1],16) for n in('hook_flip','hook_pad','hook_rate')}
m=re.search(r'^\.data\s+(\d+)',t,re.M);assert not m or m[1]=='0','the hooks must have no data'
assert at['hook_flip']==0 and 0<len(b)<=0x1900,(at,len(b))
open(d+'/hooks_code.h','w').write('enum { HOOK_PAD = %d, HOOK_RATE = %d };\nstatic const unsigned char HOOKS[] = {%s};\n'%(at['hook_pad'],at['hook_rate'],','.join(map(str,b))));print('hooks',len(b),'bytes')
PY
"$(tool clang)" --target=x86_64-unknown-none-elf -O2 -ffreestanding -fno-builtin -fno-stack-protector -fno-asynchronous-unwind-tables -fno-jump-tables -fPIC -mno-red-zone -mgeneral-regs-only -Wall -Wextra -Werror -c src/any_hooks.c -o "$out/any.o"
"$(tool ld.lld)" -T src/any_hooks.ld -e any_memsize -o "$out/any.elf" "$out/any.o"
"$(tool llvm-objcopy)" -O binary -j .text "$out/any.elf" "$out/any.bin"
"$(tool llvm-nm)" "$out/any.elf" > "$out/any.txt"; "$(tool llvm-size)" -A "$out/any.elf" >> "$out/any.txt"
python3 -I - "$out" <<'PY'
import re,struct,sys;d=sys.argv[1];t=open(d+'/any.txt').read();b=open(d+'/any.bin','rb').read()
m=re.search(r'^\.data\s+(\d+)',t,re.M);assert not m or m[1]=='0','the hooks must have no data'
at={n.upper():int(re.search(r'^(\w+) T any_'+n+'$',t,re.M)[1],16) for n in('memsize','register','dcb_flip','cpu_flip','submit','rate','output','allocate','allocate_main','available')}
marks=0;i=0
while i+8<=len(b):
    if struct.unpack_from('<Q',b,i)[0]-0x5245484554415453 in range(0xC00):marks+=1;i+=8
    else:i+=1
assert marks and len(b)<0x2C00
open(d+'/any_code.h','w').write('enum { ANY_MEMSIZE = %d, ANY_REGISTER = %d, ANY_DCB = %d, ANY_CPU = %d, ANY_SUBMIT = %d, ANY_RATE = %d, ANY_OUTPUT = %d, ANY_ALLOCATE = %d, ANY_ALLOCATE_MAIN = %d, ANY_AVAILABLE = %d, ANY_MARKS = %d };\nstatic const unsigned char ANY_CODE[] = {%s};\n'%(at['MEMSIZE'],at['REGISTER'],at['DCB_FLIP'],at['CPU_FLIP'],at['SUBMIT'],at['RATE'],at['OUTPUT'],at['ALLOCATE'],at['ALLOCATE_MAIN'],at['AVAILABLE'],marks,','.join(map(str,b))));print('hooks for any game',len(b),'bytes,',marks,'marks')
PY
"$sdk/bin/prospero-clang" -std=gnu17 -O2 -Wall -Wextra -Wno-missing-field-initializers -fno-plt -DENGINE_ID="\"$id\"" -I"$out" -I. -o "$out/engine.elf" src/{main,any,refresh,system,prepare,picture,fsr,lsfg,textures}.c src/data.S -lpthread -lkernel_sys
python3 -I - "$out" "$id" <<'PY'
import sys,zlib;d=sys.argv[1];e=open(d+'/engine.elf','rb').read()
open(d+'/engine.z','wb').write(zlib.compress(e,9))
open(d+'/engine.inc','w').write('static constexpr unsigned engineSize=%d;\nstatic constexpr char engineId[]="%s";\n'%(len(e),sys.argv[2]));print('engine',len(e),'bytes')
PY
