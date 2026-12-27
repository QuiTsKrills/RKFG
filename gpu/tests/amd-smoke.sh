#!/usr/bin/env bash
# Linux, Vulkan 1.3, Vulkan SDK vagy disztribúciós fejlesztői csomag, clang++.
set -euo pipefail
cd "$(dirname "$0")/../amd"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for f in src/components/*/*.cpp src/backends/vk/ffx_vk.cpp src/shared/ffx_{object_management,breadcrumbs_list,message}.cpp adapter.cpp blobs.cpp; do
    clang++ -std=c++20 -fms-extensions -include compat.h -Iinclude -Isrc/shared \
        -Isrc/backends/shared -I../external -DNDEBUG -w -c "$f" -o "$tmp/$(basename "$f").o"
done
clang++ -std=c++20 -I. -I../external ../tests/amd_smoke.cpp "$tmp"/*.o -l:libvulkan.so.1 -o "$tmp/test"
for pair in "1 1280" "1 1920" "0 1129" "1 960"; do
    read -r fg width <<< "$pair"
    "$tmp/test" "$fg" "$width"
done
