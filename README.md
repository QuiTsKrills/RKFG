# RKFG

**Universal frame generator** for PS5 games, with an in-game overlay and a web dashboard.

Nothing in it is made for a single game: RKFG works from the finished pictures, and finds out by itself how each game uses its display and its memory.

> **Experimental.** RKFG is for consoles that already run homebrew. It changes ShellUI while a game is running and, if you switch frame generation on, the code and memory of the game that runs. Use it offline, in story mode, at your own risk.

![Dashboard](docs/dashboard.png)

*Dashboard with sample data.*

## What it does

| Part | What it gives you | Status |
| --- | --- | --- |
| Overlay | FPS, frame time, 1% low, CPU, GPU, memory, fan, power and SSD readings over any game | Works |
| RKFG Test | A Vulkan test app with MihawkGen and FSR 3.1 frame generation, upscaling and a benchmark | Works |
| Web dashboard | Live readings and every setting, from a phone or PC | Works |
| Frame generation in PS5 games | MihawkGen, FSR 3.1 or LSFG 4 from the finished pictures: 30 to 60 FPS, 60 to 120 at 120 Hz | All three ran in GTA VI, Sons of Sparta and Dying Light: The Beast on a base PS5 |
| Lower render resolution | 540p to 1080p, where the game follows the screen | Experimental |
| Motion blur | Three strengths over all of the picture but its signs, together with frame generation | Experimental |

Upscaling only works in RKFG Test and in apps with RKFG support.

## Install

1. Download `RKFG-0.8.9.elf`.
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
- Only one overlay can draw. While PrefBar runs, the page says **PREFBAR ACTIVE - KILL THE PROCESS** and RKFG's stays off; it comes back when PrefBar has stopped. If something of it stays on the screen, restart the console.

## Frame generation in games

It works on PS5 games in general, from their finished pictures. PS4 games do not work. Your payload loader must listen on port 9021, because RKFG starts the engine through it. Use it offline only, and save first.

1. Choose **Frame Gen → MihawkGen**, **FSR 3.1** or **LSFG 4** (below) on the web page or in RKFG Test and wait for **Ready**.
2. Start the game. After about ten seconds of drawing frame generation comes on. You can change between the generators while you play.

Hold **L1 + R1 + Left** to turn it off or on while you play. The setting is kept, so later starts need no steps. The overlay shows the split, for example `30 + 30`.

| Setting | In a game |
| --- | --- |
| Fixed | 2×, 3× or 4×: always so many pictures for each of the game's. At 120 Hz a game at 30 becomes 60, 90 or 120. One that can do more is held to what the screen has room for: 60 FPS at 2×, 40 at 3× and 30 at 4× |
| Adaptive | 60, 90 or 120 FPS: as many pictures as that takes. The game is held to the fastest even part of the goal it can keep: for 120 that is 60, 40 or 30 FPS, for 90 it is 45 or 30, for 60 it is 30 |
| Guard strength | Looks for places where the two pictures of the game do not agree and picks a better motion or one of the two, so that there are fewer ghosts. 0 is off |
| Force 120 Hz | RKFG asks for 120 Hz by itself when it needs it. This is for games that do not say they support it. Set it before the game starts; the screen must take 120 Hz. RKFG makes the system accept it (firmware 11.00 to 12.70, until the console restarts) |
| Low latency | At most two frames wait for the screen instead of three |
| Display: Resolution | Original leaves the game as it is. From the game's next start, see below |
| Display: Motion blur | At once. In a game that leaves room for few pictures only the added ones are blurred |

A game keeps the frame rate it has by itself. RKFG watches it at 60 Hz for some seconds first, twice, so frame generation pauses for a moment soon after the start. A game made for 30 FPS stays at 30, because many such games would run too fast otherwise.

All three generators share the last steps: MihawkGen's and LSFG 4's motion is joined with what FSR's search finds, and signs that stand still are kept apart from what moves behind them.

The web page greys out what has no effect in the game that runs. It also says why a game is left alone: its display is set up in a way RKFG does not know, it leaves no memory, or it closed twice soon after a start. That last note is kept until RKFG starts again. Switch off other frame generation mods and 60 FPS patches. Some games have to be restarted once before frames are added (**Restart the game once**): RKFG first looks at how such a game divides the memory, and makes room from the next start on. It keeps that for each game, in `/data/rkfg/fg/engine.memory-<title>`.

### Resolution

There is no switch for this that all games share. RKFG tells the game that the screen has the chosen size: 540p, 720p, 900p or 1080p. Many games then render less. Some ignore it, some only know 1080p and 4K, and a few may draw wrongly or close: choose Original again for those. A game that then draws small, with black around it, is recognised by that after a few seconds, whichever game it is, and its picture is made large with FSR 1; a map or text that the game draws at the size for 4K is then large, too. LSFG 4 needs pictures of 1080p or more.

### LSFG 4

LSFG 4 is the frame generation of Lossless Scaling, a paid program by THS. RKFG contains nothing of it: you make a file from your own copy. It needs `Lossless.dll` of version 3.3.0.0 and Linux or WSL:

```bash
sudo apt install nodejs glslang-tools spirv-tools mesa-vulkan-drivers libvulkan1
python3 tools/lsfg/make.py "/mnt/c/Program Files (x86)/Steam/steamapps/common/Lossless Scaling/Lossless.dll"
```

Copy the `lsfg4.bin` it makes to `/data/rkfg/lsfg/` on the PS5. The **LSFG 4** button then appears under **Frame Gen**. A file made with 0.5.4 or before has to be made again. Add `lsfg4.bin light` to the command for a lighter one. Do not share `Lossless.dll` or `lsfg4.bin`.

The motion comes from your file; what follows, which draws the added frame, is RKFG's own.

## Safety

- The overlay disappears when the game closes, and about five seconds after it stops drawing.
- If ShellUI restarts twice within ten minutes, RKFG stops loading the overlay.
- Frame generation pauses on the home screen, at 88 °C and when the console goes to rest. It continues by itself, after heat at 80 °C.
- If a game closes twice within a minute of generation starting, it is left alone.
- The engine only writes to places in the game that hold exactly what it expects.
- Create the file `/data/rkfg/disable` to keep RKFG out of ShellUI and games. Delete it to allow RKFG again.

If something goes wrong, attach `/data/rkfg/rkfg-ovl.log` and `/data/rkfg/rkfg-renderer.log` to your report. For frame generation also attach `/data/rkfg/fg/engine.log`.

## Tested on

The overlay and frame generation have been used on a base PS5 with firmware 12.02 in SDR: GTA VI, Sons of Sparta and Dying Light: The Beast, the last from 60 to 120 FPS. Other consoles, firmware versions and HDR are untested.

## Build

You need Linux, LLVM 19, Python 3 and the [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk). The app build downloads its own PS5 Vulkan dependencies.

```bash
export PS5_PAYLOAD_SDK=/path/to/ps5-payload-sdk
LLVM_CONFIG=llvm-config-19 bash gpu/build-ps5.sh   # RKFG Test
bash build.sh                                      # out/RKFG-0.8.9.elf
```

`build.sh` also builds the engine in `engine/`. Tests are described in [docs/TESTING.md](docs/TESTING.md).

## Credits

- [PS5_MihawkGen](https://github.com/mihawk-99/PS5_MihawkGen) by Mihawk: frame generation, its network and the PS5 Vulkan base
- [PrefBar](https://github.com/X1NONs/PrefBar) by X1NONs, with work by porhe911, khalifa007 and erickdavestech: the overlay's renderer, injector and sensor readings (`overlay/`)
- [LPZ-Framegen](https://github.com/Lilpez/LPZ-Framegen) by Lilpez and contributors: the method and data behind the engine in `engine/`
- [PS5-FGNG](https://github.com/Swordpdf/ps5-fgng) by Sword: FSR 3.1 shaders, the way LSFG 4 is converted
- [Prism5](https://github.com/HSgod/Prism5) by HSgod and contributors: the way into games in general
- [ps5-force-120hz](https://github.com/dsancalm/ps5-force-120hz) and [PS Patch System](https://github.com/illusionyy/ps-patch-system): 120 Hz for every game
- [VI-Patch](https://github.com/ZiZc3/VI-Patch) by ZiZc3, FPS Unlocker, ViceTuner, amalgam and danidomi: the GTA VI settings of versions before 0.8.9
- AMD FidelityFX SDK, Sascha Willems' Vulkan examples and the PS5 Payload SDK by John Törnblom

The full list is in [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt).

## Licence

RKFG is free software under the [GNU GPL, version 3 or later](LICENSE). Parts from other projects keep their own licences. If you share a build, share its source code too.

RKFG is not affiliated with or endorsed by Sony Interactive Entertainment, Rockstar Games or AMD. It contains no game files.
