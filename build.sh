#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
mkdir -p out
if [[ ${1:-} == host ]];then
 c++ -std=c++20 -O2 -Isrc src/{main,rkfg_web}.cpp -o /tmp/controller031
 exit
fi
sdk="${PS5_PAYLOAD_SDK:?Set PS5_PAYLOAD_SDK}"
cc="$sdk/bin/prospero-clang++"
if [[ ${1:-} == bundle ]];then
 python3 pack.py
 "$cc" -std=c++20 -O2 -DVK_EXAMPLE_PS5 -DEMBED_APP -Isrc src/{main,rkfg_web}.cpp src/embed.S -o out/RKFG.elf
 exit
fi
"$cc" -std=c++20 -O2 -DVK_EXAMPLE_PS5 -Isrc src/{main,rkfg_web}.cpp -o out/RKFG-Controller.elf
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
