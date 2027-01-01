#!/usr/bin/env bash
# Frame generation in games RKFG knows nothing of, on a PC (Linux, x86-64). LSFG4=<your lsfg4.bin>; after engine/build.sh
set -e; cd "$(dirname "$0")/.."; d=$(mktemp -d); trap 'rm -rf "$d"' EXIT
gcc -std=gnu17 -g -O1 -w -Iout/engine -I. -Iengine -DDIR="\"$d\"" -DENGINE_ID='"test"' -DLSFG_FILE="\"$d/lsfg4.bin\"" engine/src/{any,lsfg,fsr,neural,picture}.c engine/src/data.S -Wa,-Iengine tests/any.c -lpthread -z noexecstack -o "$d/any"
one() { timeout 400 stdbuf -oL "$d/any" "$LSFG4" $1; }
knows() { grep -q "^$2" "$d/engine.memory-PPSA00001" && echo "$1: remembered as $2"; }
for m in ${@:-three two shuffle small cpu fast full fp odd hd sd ps4 late library tight refuse force lost split room nook fsr fsrodd fsrtwo adapt adaptlsfg few sag climb lock locknet known net nettwo adaptnet part part4 partnet partlsfg greedy pool quit}; do
  rm -f "$d"/closed-* "$d"/engine.60-* "$d"/engine.memory-*
  case $m in
    greedy) one $m; knows $m "memory 1 0 0 0";; # has such sizes in its code, but asks for what there is
    pool) one pool; knows pool "memory 2 0 0 0 185c00000 3"; one pool2; knows pool "memory 2 1 0 0 185c00000 3" # a pool of a fixed size, asked for last: looked at, then made smaller
      one pool3; knows pool "memory 2 0 0 0 177000000 3" # another version of the game
      echo "memory 1 0 0 0 0 0" >"$d/engine.memory-PPSA00001"; one pool0; knows pool "memory 3 0 1 0"; one pool; knows pool "memory 2 0 1 0 185c00000 3";; # wrongly known: it crashes, and is looked at
    quit) one quit; knows quit "memory 3 0 1 0"; echo "memory 1 1 0 0 0 0" >"$d/engine.memory-PPSA00001"; one quit; knows quit "memory 1 1 1 0";;
    *) one $m; case $m in ps4|late) ;; full|tight|refuse|fp|odd) knows $m "memory 1";; *) knows $m "memory 1 1 0 0";; esac;;
  esac
done
