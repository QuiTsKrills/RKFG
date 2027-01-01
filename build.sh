#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
mkdir -p out
if [[ ${1:-} == host ]];then
 c++ -std=c++20 -O2 -I. -Isrc src/{main,rkfg_web}.cpp -o /tmp/controller036
 exit
fi
sdk="${PS5_PAYLOAD_SDK:?Set PS5_PAYLOAD_SDK}"
cc="$sdk/bin/prospero-clang++"
# The overlay's renderer, which runs inside SceShellUI.
ov=overlay
inc=(-I$ov/include -I$ov/src -I$ov/src/compat -I$ov/src/renderer -I. -Isrc)
opt=(-DPS5 -DVK_EXAMPLE_PS5 -fPIC -march=znver2 -O2 -ffunction-sections -fdata-sections)
"$cc" -std=c++20 "${opt[@]}" -fvisibility=hidden -shared "${inc[@]}" \
 -Wl,--gc-sections -Wl,-Bsymbolic -Wl,-e,elf_main -Wl,-soname,libRKFG_ShellUI.so \
 -Wl,--unresolved-symbols=ignore-all -Wl,-z,now -Wl,--hash-style=sysv \
 $ov/src/renderer/shellui{,_entry}.cpp \
 -lkernel_sys -lSceLibcInternal -lSceNet -o out/overlay-renderer.elf
python3 $ov/tools/embed_binary.py out/overlay-renderer.elf out/renderer_blob.cpp
bash engine/build.sh
"$sdk/bin/prospero-clang" -c src/engine.S -o out/engine.o
# Injector, hook controller and game detection.
overlay=(-lpthread -lkernel_sys)
for f in $ov/src/{stable_elfldr_bridge,compat/pt,sensors,flips}.c;do
 o="out/$(basename "${f%.c}").o"
 "$sdk/bin/prospero-clang" -std=gnu17 "${opt[@]}" "${inc[@]}" -c "$f" -o "$o"
 overlay+=("$o")
done
for f in $ov/src/{firmware,game_process,remote_call,shellui_hook_controller,shellui_injector,stable_shellui_injector,overlay}.cpp out/renderer_blob.cpp;do
 o="out/$(basename "${f%.cpp}").o"
 "$cc" -std=c++20 "${opt[@]}" "${inc[@]}" -c "$f" -o "$o"
 overlay+=("$o")
done
"$sdk/bin/prospero-clang" -std=gnu17 "${opt[@]}" -DMINIZ_NO_ARCHIVE_APIS -c external/miniz/miniz.c -o out/miniz.o
overlay+=(out/miniz.o out/engine.o)
python3 pack.py
"$cc" -std=c++20 -O2 -DVK_EXAMPLE_PS5 -DEMBED_APP -I. -Isrc src/{main,rkfg_web}.cpp src/embed.S "${overlay[@]}" -o "out/RKFG-0.8.9.elf"
