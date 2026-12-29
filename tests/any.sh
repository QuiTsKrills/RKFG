#!/usr/bin/env bash
# Frame generation in games RKFG knows nothing of, on a PC (Linux, x86-64). LSFG4=<your lsfg4.bin>; after engine/build.sh
set -e; cd "$(dirname "$0")/.."; d=$(mktemp -d); trap 'rm -rf "$d"' EXIT
gcc -std=gnu17 -g -O1 -w -Iout/engine -I. -Iengine -DDIR="\"$d\"" -DENGINE_ID='"test"' -DLSFG_FILE="\"$d/lsfg4.bin\"" engine/src/{any,lsfg,fsr,picture}.c engine/src/data.S -Wa,-Iengine tests/any.c -lpthread -z noexecstack -o "$d/any"
for m in ${@:-three two shuffle small cpu fast full fp odd ps4 late library tight refuse force lost split fsr fsrodd fsrtwo adapt adaptlsfg few sag}; do rm -f "$d"/closed-*; timeout 150 "$d/any" "$LSFG4" $m; done
