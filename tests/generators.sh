#!/bin/bash
# FSR 3.1's passes, MihawkGen's (NEURAL=<folder with its shaders as SPIR-V>) and LSFG 4's on the PC's Vulkan. Needs glslangValidator and a driver; Mesa's software one will do.
set -e; cd "$(dirname "$0")/.."; d=$(mktemp -d); trap 'rm -rf "$d"' EXIT; mkdir "$d/spv"
while read -r n f o; do case $n in ''|\#*) continue;; esac
glslangValidator -V --target-env vulkan1.1 -Iengine/shaders/fsr $o "engine/shaders/fsr/$f" -o "$d/spv/$n.spv" >/dev/null; done < engine/shaders/fsr/programs.txt
for f in fsr picture lsfg neural; do gcc -w -O1 -I. -Iengine -c engine/src/$f.c -o "$d/$f.o"; done; gcc -Iexternal -Iexternal/volk -c external/volk/volk.c -o "$d/volk.o"
g++ -std=c++20 -O2 -w -fpermissive -D_Static_assert=static_assert -Iexternal -Iexternal/volk -I. -Iengine tests/generators.cpp "$d"/*.o -ldl -o "$d/fsr"; "$d/fsr" "$d/spv" $1
# LSFG 4 with your own file: LOSSLESS=<Lossless.dll>
[ -z "$LOSSLESS" ] || { mkdir "$d/own"; KEEP="$d/own" python3 tools/lsfg/make.py "$LOSSLESS" "$d/lsfg4.bin" $LIGHT
python3 -c "import json;print(*[l.split()[2].split('.')[0] for l in json.load(open('tools/lsfg/graph.json'))['graphs']['3840x2160']['33'] if l.startswith('shader')])" > "$d/names"
"$d/fsr" "$d/own" "${1:-$d}" "$d/lsfg4.bin" "$d/names" "$d/spv"
# the same in RKFG Test
g++ -std=c++20 -O2 -w -fpermissive -Iexternal -Iexternal/volk -I. tests/lsfg-app.cpp external/volk/volk.c -ldl -o "$d/app"; "$d/app" "$d/lsfg4.bin"; }
