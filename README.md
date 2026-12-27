# RKFG Test 0.3.5

RKFG is a standalone PS5 homebrew test application and local web controller. The app renders its own Vulkan benchmark and draws the monitor in the top right. Other games can use the separate PrefBar overlay. Detailed source and generated frame counts require a compatible client. A detected title alone cannot provide FPS or enable frame generation.

## Setup

Close the existing app and stop the previous controller. Start RKFG-0.3.5.elf on a supported homebrew environment. It contains the complete application. The installer targets /data/homebrew/PPSA99317. It recognizes the 0.3.4 release by metadata and executable size, moves that version to /data/RKFG/0.3.5-364a3a823a/previous and preserves the controller settings. It leaves mismatched installations alone. If ShadowMountPlus is present, the installer adds the path to its manual list if missing. Registration and icon availability depend on ShadowMountPlus.

Open the console address on the port in the startup notification, normally 8765. Use a trusted private network. The dashboard has no PIN. Do not expose it to the internet.

## FPS in other games

The standalone controller attempts to measure display flips through the PS5 display controller when no RKFG client is connected. The web Monitor labels this as Display flips. These samples are system-wide. A title hint does not establish ownership of a flip. The counter can include repeated images and system UI. Unsupported or inactive counters display a dash. This does not enable frame generation inside other games.

For on-screen FPS, run [PrefBar 0.4.2](https://github.com/X1NONs/PrefBar/releases/tag/v0.4.2) separately. The RKFG ELF contains the test application and controller. It does not contain a system overlay renderer.

On the controller web panel choose Monitor → Game FPS · Top right → On. This saves an FPS-only layout in PrefBar, replacing the existing metric selection, anchor and orientation. Off hides the overlay and keeps the layout. Other PrefBar settings are preserved. RKFG Test has a separate overlay switch.

You can make the selection before PrefBar starts. Pending requests survive a restart and are retried until the local PrefBar API on port 8998 acknowledges the save. The most recent choice wins. Start your game after the settings are saved. Changes apply at the next game session. Three touchpad clicks toggle visibility by default. Configured indicates a saved preference. Neither physical visibility nor compatibility with every game has been verified.

Fresh PrefBar status takes priority over direct display measurements when available. Samples older than four seconds are discarded. RKFG Test takes priority over both. Its own overlay toggle remains independent.

## Controls

- Frame Gen offers Off, MihawkGen and FSR 3.1. Adaptive MihawkGen targets 60, 90 or 120 FPS. Fixed mode doubles the source rate. For example, 40 becomes 80 FPS. A saved adaptive target of 80 migrates to 90.
- Processing resolution selects MihawkGen's internal working resolution. Output stays at 1080p. Auto starts at 720p on a fresh run and steps between 540p, 720p, 900p and 1080p. Two slow samples lower quality. Three strong samples can raise it, with a 20 second cooldown after a drop. Timed runs include any switching cost. Use manual quality for comparisons. The 900p preset is aligned to 1600 × 896. Experimental 1440p is manual only. The network reuses input preprocessing within a source pair and shares scratch images on one ordered queue. Anti-Ghosting protects scene cuts. Guard strength is an independent per-pixel control.
- Upscaling offers independent FSR scaling and sharpening. The menu background always uses the native resolution.
- Benchmark opens the lantern scene. Start a timed measurement with Start benchmark.
- Monitor toggles the in-app overlay. Options hides the settings window. The web Monitor tab also offers a separate browser view at /#monitor.

## Application detection

A compatible client identifies its title in a local frame report. RKFG Test reports PPSA99317. The web overlay badge becomes active after a client reports submitting a frame with its monitor. This is not a physical display check.

Without a connected client the controller checks visible top-level directory names under /mnt/sandbox once per second. A matching PPSA or CUSA identifier is only a hint. It may be stale and may refer to a background title. Multiple candidates remain ambiguous. When the directory is unavailable the panel reports this. No game files or memory are read. No game code is changed.

## Build and verification

With the PS5 Vulkan dependencies and Payload SDK configured, run the following from the source directory.

```bash
bash gpu/build-ps5.sh
bash build.sh bundle
bash build.sh host
bash gpu/build-ps5.sh --web-test
python3 tests/identity.py
python3 tests/menu.py
g++ -std=c++20 -Isrc tests/display.cpp -o /tmp/display34 && /tmp/display34
python3 tests/display.py
RKFG_RES_TEST=1 bash tests/vulkan.sh
g++ -std=c++20 -O2 -Isrc -DEMBED_APP src/{main,rkfg_web}.cpp src/embed.S -o /tmp/embedded035
python3 tests/upgrade.py
```

The host tests use synthetic telemetry and temporary title directories. Browser tests use Python Playwright and /tmp/chromium. Physical PS5 detection, rendering and performance require hardware testing. This release has not been published. See LICENSE.md and the third-party notices for licensing information.
