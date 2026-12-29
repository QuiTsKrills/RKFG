#!/usr/bin/env bash
# The frame generation engine on a PC (Linux, x86-64). Build it for the console first: that makes out/engine/hooks_code.h.
set -e; cd "$(dirname "$0")/.."; d=$(mktemp -d)
o=(-std=gnu17 -g -O1 -w -Iout/engine -I. -Iengine -DDIR="\"$d\"" -DENGINE_ID='"test"' -DLSFG_FILE="\"$d/lsfg4.bin\"")
gcc "${o[@]}" -Dmain=engine_main -c engine/src/main.c -o $d/main.o
gcc "${o[@]}" $d/main.o engine/src/{prepare,picture,fsr,lsfg,textures}.c -x assembler-with-cpp -Wa,-Iengine engine/src/data.S -x c tests/engine.c -lpthread -z noexecstack -o $d/engine
for m in "" hdr mode early fast;do echo "== ${m:-sdr}"; timeout 200 $d/engine $m;done
