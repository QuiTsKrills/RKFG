# RKFG

Frame generation, an in-game overlay and a web dashboard for PS5 homebrew.

[Magyar leírás](#magyarul)

> **Experimental.** RKFG is for consoles that already run homebrew. It changes ShellUI while a game is running and, if you switch frame generation on, GTA VI's code and memory. Use it offline, in story mode, at your own risk.

![Dashboard](docs/dashboard.png)

*Dashboard with sample data.*

## What it does

| Part | What it gives you | Status |
| --- | --- | --- |
| Overlay | FPS, frame time, 1% low, CPU, GPU, memory, fan, power and SSD readings over any game | Works |
| RKFG Test | A Vulkan test app with MihawkGen and FSR 3.1 frame generation, upscaling and a benchmark | Works |
| Web dashboard | Live readings and every setting, from a phone or PC | Works |
| Other PS5 games | FSR 3.1 (made from the finished pictures) or LSFG 4: 30 to 60 FPS, 60 to 120 at 120 Hz | LSFG 4 ran in two games on a base PS5; FSR 3.1 is new and untested on the console |
| GTA VI frame generation | MihawkGen, FSR 3.1 or LSFG 4 in the game itself, 30 to 60 FPS, more at 120 Hz | MihawkGen works on a base PS5; FSR 3.1 and LSFG 4 are new and untested on the console |

Upscaling only works in RKFG Test and in apps with RKFG support.

## Install

1. Download `RKFG-0.7.1.elf`.
2. Close RKFG Test if it is open.
3. Send the ELF to your console's payload loader. A running RKFG is replaced.
4. Open the address `http://<PS5 IP>:8765` in a browser. The start notification shows the port.

The ELF also installs RKFG Test into `/data/homebrew/PPSA99317`, for ShadowMountPlus. An older RKFG Test is moved to `/data/RKFG`, not deleted.

RKFG has no password. Use it on a home network only and never open its port to the internet.

## Overlay

Switch it on under **Dashboard → Overlay**, in RKFG Test, or with three quick clicks on the touchpad during a game. You can choose the corner, one of three sizes and each reading. The touchpad works once the overlay has been shown since the last restart.

- A new game gets three seconds to settle before the overlay appears.
- RAM and VRAM are two shares of the same 16 GB. The colour turns amber, then red, as a share fills up.
- There is no GPU load reading.
- If PrefBar is running, it keeps drawing its own overlay.

## GTA VI frame generation

It needs a **base PS5** and **PPSA38500 version 01.002.001**. Your payload loader must listen on port 9021, because RKFG starts the engine through it.

1. Choose **Frame Gen → MihawkGen** or **FSR 3.1** on the web page or in RKFG Test and wait for **Ready**.
2. Start the game in story mode. Frame generation comes on by itself when the game has loaded.

You can change between the two while you play. Guard strength and Anti-ghosting are for MihawkGen; FSR 3.1 has its own checks.

Hold **L1 + R1 + Left** to turn it off or on while you play. The setting is kept, so later starts need no steps. The overlay shows the split, for example `30 + 30`.

The same settings serve RKFG Test and the game. In the game they mean:

| Setting | In GTA VI |
| --- | --- |
| Resolution | What the game renders at, from its next start: Auto 55% of 4K, 1080p or less 50%, 1440p 60%, the most the network can take |
| Guard strength | From 50%: checks the whole picture for ghosts, and fixes the screen edges and moving text |
| Anti-ghosting | Below 50% guard: the check for ghosts alone. From 50% it is part of the guard |
| Low latency | At most two frames wait for the screen instead of three |
| Mode, Target | Adaptive with 90 or 120 adds two frames instead of one. Needs a 120 Hz output. 120 lifts the game to 40 FPS from its next start; what you get depends on what the GPU can do. At about 30 real FPS a 120 target runs as an even 90. Below 26 it goes back to one added frame |

Sharpness and the upscaler do not reach the game yet. The engine also lightens some graphics settings to make room on the GPU.

Switch off any 60 FPS patch and other frame generation mods.

## Other PS5 games

With **FSR 3.1** or **LSFG 4** (below) RKFG also adds frames in PS5 games it knows nothing of. FSR 3.1 needs no file; here it works from the finished pictures, without the game's motion and depth. PS4 games do not work.

1. Choose **Frame Gen → FSR 3.1** or **LSFG 4** and wait for **Ready**.
2. Start the game. After about ten seconds of drawing frame generation comes on.

A game that runs at 60 FPS by itself needs **Force 120 Hz**, set before it starts, and a screen that takes 120 Hz: 60 then becomes 120. The system refuses 120 Hz to games that do not say they support it; with this switch on, RKFG makes it accept them (firmware 11.00 to 12.70, until the console restarts). **Adaptive** follows a **Target FPS** from 30 to 120 instead of always doubling: each frame of the game gets as many added ones as it takes, up to three with FSR 3.1, each for the exact moment it is shown. The target cannot go below what the game does by itself. Above 60 it needs a 120 Hz output, and more than one added frame needs memory that is only free when the game starts, so choose Adaptive before that. GTA VI goes to the nearest of 60, 90 and 120. The web page greys out what has no effect in the game that runs. The web page says why a game is left alone: its display is set up in a way RKFG does not know, it leaves no memory, or it closed twice soon after a start. That last note is kept until RKFG starts again. Use it offline only, and save first.

### LSFG 4

LSFG 4 is the frame generation of Lossless Scaling, a paid program by THS. RKFG contains nothing of it: you make a file from your own copy. It needs `Lossless.dll` of version 3.3.0.0 and Linux or WSL:

```bash
sudo apt install nodejs glslang-tools spirv-tools mesa-vulkan-drivers libvulkan1
python3 tools/lsfg/make.py "/mnt/c/Program Files (x86)/Steam/steamapps/common/Lossless Scaling/Lossless.dll"
```

Copy the `lsfg4.bin` it makes to `/data/rkfg/lsfg/` on the PS5. The **LSFG 4** button then appears under **Frame Gen**. A file made with 0.5.4 or before has to be made again. Add `lsfg4.bin light` to the command for a lighter one. Do not share `Lossless.dll` or `lsfg4.bin`.

It only sees the finished picture, not the game's motion, so the HUD and the edges of moving things come out less clean than with the other two, and it asks more of the GPU.

## Safety

- The overlay disappears when the game closes, and about five seconds after it stops drawing.
- If ShellUI restarts twice within ten minutes, RKFG stops loading the overlay.
- Frame generation pauses on the home screen, at 88 °C and when the console goes to rest. It continues by itself, after heat at 80 °C.
- If GTA VI closes twice within a minute of generation starting, it turns itself off.
- The engine only writes to places in the game that hold exactly what it expects.
- Create the file `/data/rkfg/disable` to keep RKFG out of ShellUI and games. Delete it to allow RKFG again.

If something goes wrong, attach `/data/rkfg/rkfg-ovl.log` and `/data/rkfg/rkfg-renderer.log` to your report. For frame generation also attach `/data/rkfg/fg/engine.log`.

## Tested on

The overlay and GTA VI frame generation have been used on a base PS5 with firmware 12.02, the latter in SDR; a 120 target gave about 99 FPS there. Other consoles, firmware versions and HDR are untested.

## Build

You need Linux, LLVM 19, Python 3 and the [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk). The app build downloads its own PS5 Vulkan dependencies.

```bash
export PS5_PAYLOAD_SDK=/path/to/ps5-payload-sdk
LLVM_CONFIG=llvm-config-19 bash gpu/build-ps5.sh   # RKFG Test
bash build.sh bundle                               # out/RKFG-0.7.1.elf
```

`build.sh` also builds the engine in `engine/`. `bash build.sh control` builds the controller without the app. Tests are described in [docs/TESTING.md](docs/TESTING.md).

## Credits

- [PS5_MihawkGen](https://github.com/mihawk-99/PS5_MihawkGen) by Mihawk: frame generation, its network and the PS5 Vulkan base
- [PrefBar](https://github.com/X1NONs/PrefBar) by X1NONs and contributors: overlay renderer, injector and sensor readings
- [LPZ-Framegen](https://github.com/Lilpez/LPZ-Framegen) by Lilpez and contributors: the method and data behind the engine in `engine/`
- AMD FidelityFX SDK, Sascha Willems' Vulkan examples and the PS5 Payload SDK by John Törnblom

The full list is in [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt).

## Licence

RKFG is free software under the [GNU GPL, version 3 or later](LICENSE). Parts from other projects keep their own licences. If you share a build, share its source code too.

RKFG is not affiliated with or endorsed by Sony Interactive Entertainment, Rockstar Games or AMD. It contains no game files.

## Magyarul

Az RKFG PS5-ös homebrew-projekt: FPS-t és konzolmérést mutat a játékok fölött, webes vezérlőpultot ad, és van egy saját tesztappja MihawkGen és FSR 3.1 képkocka-generálással.

1. Töltsd le az `RKFG-0.7.1.elf` fájlt, és zárd be az RKFG Testet.
2. Küldd el a konzol payload-betöltőjének.
3. Nyisd meg böngészőben: `http://<PS5 IP>:8765`.
4. Az overlay a **Dashboard → Overlay** kapcsolóval vagy játék közben három gyors touchpad-kattintással indul.

A GTA VI-hoz a weben vagy az appban válaszd a **Frame Gen → MihawkGen** vagy **FSR 3.1** gombot, várd meg a **Ready** feliratot, és indítsd a játékot. Alap PS5 és a játék 01.002.001-es verziója kell hozzá. Betöltés után magától bekapcsol. Csak offline, történetmódban használd.

Ha baj van, a `/data/rkfg/disable` fájl létrehozása mindent letilt.
