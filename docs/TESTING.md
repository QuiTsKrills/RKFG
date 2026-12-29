# Tests

These run on a PC. Injection, drawing and performance can only be tested on a console.

```bash
# the frame generation engine against a stand-in game: after `bash engine/build.sh`, takes three minutes
bash tests/engine.sh

# the passes of FSR 3.1 (and with LOSSLESS=<Lossless.dll> of LSFG 4) on a moving scene with the PC's Vulkan; prints how close the added frames are
bash tests/generators.sh
# (LSFG4=<your lsfg4.bin> before tests/engine.sh above also tests its part of the engine)

# how the game's program and libraries are found
bash tests/records.sh

# the same for games in general, with your own lsfg4.bin
LSFG4=<lsfg4.bin> bash tests/any.sh

# RKFG's control of it
g++ -std=c++20 -DFG_PORT=19021 -I. -Isrc src/{main,rkfg_web}.cpp -lpthread -o /tmp/controllerfg
python3 tests/framegen.py

gcc -Ioverlay/prefbar/src tests/flips.c -o /tmp/flips && /tmp/flips

# needs a writable /data/rkfg
g++ -std=c++20 -DVK_EXAMPLE_PS5 -I. -Isrc -Ioverlay/prefbar/include -Ioverlay/prefbar/src \
  tests/overlay.cpp overlay/overlay.cpp -lpthread -o /tmp/overlay && /tmp/overlay

# needs Playwright for Python
bash build.sh host
g++ -std=c++20 -I. -Isrc tests/oldapp.cpp -o /tmp/rkfg-oldapp
g++ -std=c++20 -I. -Isrc tests/newapp.cpp -o /tmp/rkfg-newapp
python3 tests/panel.py

# installer, after `bash build.sh bundle`; needs an older PPSA99317 folder
gcc -O2 -DMINIZ_NO_ARCHIVE_APIS -c external/miniz/miniz.c -o /tmp/miniz.o
g++ -std=c++20 -O2 -I. -Isrc -DEMBED_APP src/{main,rkfg_web}.cpp src/embed.S /tmp/miniz.o -lpthread -o /tmp/embedded039
python3 tests/upgrade.py <older PPSA99317 folder>
```
