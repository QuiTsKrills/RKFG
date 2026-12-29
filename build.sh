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
# Overlay: PrefBar's PUI renderer (runs inside SceShellUI), recoloured for RKFG.
pb=overlay/prefbar
inc=(-I$pb/include -I$pb/src -I$pb/src/compat -I$pb/src/shellui_payload -I. -Isrc)
opt=(-DPS5 -DVK_EXAMPLE_PS5 -fPIC -march=znver2 -O2 -ffunction-sections -fdata-sections)
"$cc" -std=c++20 "${opt[@]}" -fvisibility=hidden -shared "${inc[@]}" \
 -Wl,--gc-sections -Wl,-Bsymbolic -Wl,-e,elf_main -Wl,-soname,libPrefBar_ShellUI.so \
 -Wl,--unresolved-symbols=ignore-all -Wl,-z,now -Wl,--hash-style=sysv \
 $pb/src/shellui_payload/prefbar_shellui{,_entry}.cpp \
 -lkernel_sys -lSceLibcInternal -lSceNet -o out/overlay-renderer.elf
python3 $pb/tools/embed_binary.py out/overlay-renderer.elf out/renderer_blob.cpp
bash engine/build.sh
"$sdk/bin/prospero-clang" -c src/engine.S -o out/engine.o
# Injector, hook controller and game detection.
overlay=(-lpthread -lkernel_sys)
for f in $pb/src/{stable_elfldr_bridge,compat/pt,sensors,flips}.c;do
 o="out/$(basename "${f%.c}").o"
 "$sdk/bin/prospero-clang" -std=gnu17 "${opt[@]}" "${inc[@]}" -c "$f" -o "$o"
 overlay+=("$o")
done
for f in $pb/src/{firmware,game_process,remote_call,shellui_hook_controller,shellui_injector,stable_shellui_injector}.cpp overlay/overlay.cpp out/renderer_blob.cpp;do
 o="out/$(basename "${f%.cpp}").o"
 "$cc" -std=c++20 "${opt[@]}" "${inc[@]}" -c "$f" -o "$o"
 overlay+=("$o")
done
"$sdk/bin/prospero-clang" -std=gnu17 "${opt[@]}" -DMINIZ_NO_ARCHIVE_APIS -c external/miniz/miniz.c -o out/miniz.o
overlay+=(out/miniz.o out/engine.o)
if [[ ${1:-} == bundle ]];then
 python3 pack.py
 "$cc" -std=c++20 -O2 -DVK_EXAMPLE_PS5 -DEMBED_APP -I. -Isrc src/{main,rkfg_web}.cpp src/embed.S "${overlay[@]}" -o "out/RKFG-0.7.1.elf"
 exit
fi
"$cc" -std=c++20 -O2 -DVK_EXAMPLE_PS5 -I. -Isrc src/{main,rkfg_web}.cpp "${overlay[@]}" -o out/RKFG-0.7.1-Controller.elf
if [[ ${1:-} == control ]];then exit;fi
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
base=(-std=c++20 -O2 -DNDEBUG -DVK_NO_PROTOTYPES -DVK_EXAMPLE_PS5 -Iexternal -Iexternal/volk -Iframegen/include -Iamd -Iamd/include -Iamd/src/shared -Iamd/src/backends/shared -include volk.h -fPIC -ffunction-sections -fdata-sections)
for f in amd/src/components/*/*.cpp amd/src/backends/vk/ffx_vk.cpp amd/src/shared/ffx_{object_management,breadcrumbs_list,message}.cpp amd/{adapter,blobs}.cpp framegen/src/*.cpp src/renderer.cpp src/capture.cpp;do
 args=()
 if [[ "$f" == amd/* ]];then args=(-include amd/compat.h -w -fms-extensions);fi
 "$cc" "${base[@]}" "${args[@]}" -c "$f" -o "$tmp/$(basename "$f").o"
done
"$sdk/bin/prospero-ar" rcs "$tmp/librkfg.a" "$tmp"/*.o
cp "$tmp/librkfg.a" out/
