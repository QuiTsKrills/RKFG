#!/usr/bin/env bash
# RKFG 0.3.5 – PS5 célfordítás. Csak helyi build, nincs kapcsolat a konzollal.
set -euo pipefail
umask 077
here=$(cd "$(dirname "$0")" && pwd)
base="${RKFG_BUILD_HOME:-$HOME/.cache/rkfg-021-gpu}"
mode="${1:-full}"
case "$mode" in full|--objects|--check|--web-test) ;; *) echo "Használat: bash build-ps5.sh [--objects | --check | --web-test]"; exit 2;; esac
if [[ "$base" != /* || "$base" == *" "* || "$base" == "$here"* ]]; then echo "A build mappa külön, abszolút, szóközmentes Linux-útvonal legyen."; exit 2; fi
mkdir -p "$base"
exec 8>"$base/.lock"
flock -n 8 || { echo "Már fut egy RKFG fordítás."; exit 2; }
if [[ "$mode" == --web-test ]]; then
    c++ -std=c++20 -O2 "$here/tests/cadence.cpp" -o "$base/cadence"
    "$base/cadence"
    c++ -std=c++20 -O2 -pthread -DRKFG_HOST_TEST "$here/ps5/src/rkfg_web.cpp" "$here/tests/web_test.cpp" -o "$base/web-test"
    python3 "$here/tests/test_web.py" "$base/web-test"
    exit 0
fi
# Ugyanannak az LLVM telepítésnek az eszközeit használjuk.
if [[ -z "${LLVM_CONFIG:-}" ]]; then
    for cmd in llvm-config-19 llvm-config-20 llvm-config-18 llvm-config; do
        if command -v "$cmd" >/dev/null; then export LLVM_CONFIG=$(command -v "$cmd"); break; fi
    done
fi
if [[ -z "${LLVM_CONFIG:-}" ]]; then echo 'Hiányzik az llvm-config. Lásd a README-t.'; exit 2; fi
export PATH="$("$LLVM_CONFIG" --bindir):$HOME/.local/bin:$PATH"
export LLVM_CONFIG_FOR_BUILD="$LLVM_CONFIG"
missing=''
tools=(git clang clang++ llvm-ar llvm-nm ld.lld make python3 sha256sum curl wget unzip tar cmake ninja glslangValidator)
if [[ "$mode" != --objects ]]; then tools+=(rsync meson pkg-config zstd); fi
for t in "${tools[@]}"; do command -v "$t" >/dev/null || missing="$missing $t"; done
if [[ -n "$missing" ]]; then echo "Hiányzó eszközök:$missing"; exit 2; fi
if [[ "$mode" != --objects ]]; then
    python3 -c 'import numpy, mako, ply, yaml, packaging'
    test -f "$(clang --print-resource-dir)/lib/linux/libclang_rt.builtins-x86_64.a" || { echo 'Hiányzik a clang-rt fejlesztői csomag.'; exit 2; }
fi
if [[ "$mode" == --check ]]; then echo "Alapeszközök OK. A Mesa függőségeit a Meson ellenőrzi."; exit 0; fi
echo 'RKFG 0.3.5 | PS5 | Frame Gen'
# A másolat a WSL saját fájlrendszerére kerül, a Windows útvonalban ékezet és szóköz is lehet.
app="$base/RKFG021GPU"
mkdir -p "$app"
(cd "$here" && tar --exclude='./build' --exclude='./dist' --exclude='./.deps' --exclude='./.git' -cf - .) | tar -xf - -C "$app"
cd "$app"
export PS5_CLANG=$(command -v clang)
export PS5_VULKAN_DIR="$base/PS5_Vulkan"
unset RADV_ARCHIVE PS5_MESA_REVISION PS5_MESA_FORK PS5_PAYLOAD_SDK_FORK
jobs="${RKFG_JOBS:-4}"
[[ "$jobs" =~ ^[1-9][0-9]?$ ]] || exit 2
export BUILD_JOBS="$jobs"
export RKFG_NINJA=$(command -v ninja)
export NINJA="$base/ninja-rkfg"
printf '%s\n' '#!/bin/sh' 'exec "$RKFG_NINJA" -j "$BUILD_JOBS" "$@"' > "$NINJA"
chmod +x "$NINJA"
python3 ps5/tools/deps.py "$mode"
for shader in scene.vert scene.frag environment.frag; do
    f=shaders/glsl/framegenlab/$shader
    glslangValidator -V --target-env vulkan1.3 "$f" -o "$f.spv"
done
glslangValidator -V --target-env vulkan1.3 shaders/glsl/framegenlab/composite.vert -o shaders/glsl/framegenlab/composite.vert.spv
glslangValidator -V --target-env vulkan1.3 shaders/glsl/framegenlab/composite.frag -o shaders/glsl/framegenlab/composite.frag.spv
sdk="$app/.deps/native/ps5-payload-sdk"
cmake -S ps5 -B build/ps5 -G Ninja -DCMAKE_TOOLCHAIN_FILE="$sdk/toolchain/prospero.cmake" \
    -DPS5_VULKAN_DIR="$PS5_VULKAN_DIR" -DCMAKE_BUILD_TYPE=Release
"$NINJA" -C build/ps5 samples
if [[ "$mode" == --objects ]]; then echo "A PS5 objektumfájlok elkészültek. Teljes linkelés nem történt."; exit 0; fi
"$NINJA" -C build/ps5 title
python3 ps5/tools/build-assets.py --install "$app/dist/PPSA99317"
cp amd/LICENSE.txt dist/PPSA99317/AMD-FidelityFX.txt
test -s dist/PPSA99317/eboot.bin && test -s dist/PPSA99317/assets/framegen/network.fgw || exit 2
out="$here/../PS5-output/$(date +%Y%m%d-%H%M%S)"
mkdir -p "$out"
cp -R dist/PPSA99317 "$out/"
cp build/ps5/eboot.elf "$out/"
echo "Elkészült: $out"
echo 'Helyi vezérlés: http://<PS5-IP>:8765/'
