#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for f in amd/src/components/*/*.cpp amd/src/backends/vk/ffx_vk.cpp amd/src/shared/ffx_{object_management,breadcrumbs_list,message}.cpp amd/{adapter,blobs}.cpp;do
 clang++ -std=c++20 -DNDEBUG -w -fms-extensions -include amd/compat.h -Iexternal -Iamd/include -Iamd/src/shared -Iamd/src/backends/shared -c "$f" -o "$tmp/$(basename "$f").o"
done
if [[ -n ${1:-} ]]; then
 bash build.sh host
 clang++ -std=c++20 -Iexternal -Iamd -Iframegen/include -Isrc tests/capture_video.cpp src/renderer.cpp src/capture.cpp framegen/src/*.cpp "$tmp"/*.o -l:libvulkan.so.1 -o /tmp/cap202
 ffmpeg -v error -i "$1" -vf scale=1920:1080 -frames:v 2 -pix_fmt rgba -f rawvideo "$tmp/in"
 python3 tests/video_check.py "$tmp/in" "$tmp/mid"
 exit 0
fi
clang++ -std=c++20 -Iexternal -Iamd -Iframegen/include -Isrc tests/amd_smoke.cpp src/renderer.cpp framegen/src/*.cpp "$tmp"/*.o -l:libvulkan.so.1 -o "$tmp/test"
"$tmp/test" 1 1920
"$tmp/test" 1 1280
"$tmp/test" 0 1129
"$tmp/test" 1 960
"$tmp/test" 1 1920 neural
"$tmp/test" 1 1280 neural

if [[ ${RKFG_RES_TEST:-0} == 1 ]];then
 "$tmp/test" 1 1920 neural 900
 "$tmp/test" 1 1920 neural 1440
fi
