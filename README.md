# Hotsuma NX — Shinobi for Nintendo Switch

**Version 0.0.4 • Nintendo Switch release • Nintendo Switch Lite tested**

An unofficial, non-commercial fan port of Shinobi (PS2, 2002, USA / SLUS-20459) to Nintendo Switch. This release uses the [Hotsuma Vita](https://github.com/GalvarinoDev/shinobi-hotsuma-vita) static recompilation runtime, rather than the earlier PCSX2-based backend. The EE and VU1 game code are compiled locally from your own copy; PS2 hardware is reimplemented or emulated. It is not a full native recreation, and it is not affiliated with SEGA or Nintendo.

## What's new
- ARM64-native execution with two VU1 workers, native world meshes and GPU skinning.
- EGL / OpenGL 4.3 (Mesa NV120), libnx input, AudioOut and native synchronization.
- Shinobi-inspired crimson launcher: 4:3 or corrected 16:9 widescreen, graphics quality, filtering, fog, cutscenes, sound and camera.
- Actual internal rendering at 720×408, 960×544 (default), 1440×816 or 1920×1088.
- Adaptive GPU 2× frame interpolation and optional top-right source/generated FPS counter.
- PNG texture dumping and HD texture replacement. Save files and settings persist.

## Performance on hardware
In a privately built 0.0.3-VU10 run on a stock Nintendo Switch Lite, the final 90 seconds of gameplay logged **59.94 source GS picture submissions per second**, with frame generation **off** during that interval. Both VU workers went from roughly 97% CPU time in the first backend build to around 8–12% in much of the later run. Some earlier sections used 30 source + 30 interpolated pictures. The player confirmed smooth gameplay.

This is a measurement of source presentation events, not a proof of every frame's visual uniqueness or of all 28 areas. Other stages, bosses, saving and the new 0.0.4 optional graphics modes still need real-device coverage. The PNG loader, resolution targets, overlay state restoration, and frame-generation shaders were tested on desktop Mesa; the NRO was linked for Switch.

## Download and install
Download the [ready-to-run NRO (29.8 MB)](https://github.com/dimadibil1337-a11y/Shinobi-Switch/releases/download/v0.0.4-hotsuma/Hotsuma-NX-0.0.4-Launcher.nro) from the [latest release](https://github.com/dimadibil1337-a11y/Shinobi-Switch/releases/latest). Your own USA Shinobi disc dump (SLUS-20459) is still required. No disc image, original music, textures, or other game assets are bundled.

Copy the NRO and your own USA `disc.iso` to `sdmc:/switch/Hotsuma-NX/` and start it via title override (hold R while opening a game, not Album applet mode). The launcher opens automatically. Press + to start; hold L+R on startup if the menu has been hidden.

## Build from your own disc
See [build instructions](hotsuma-nx/BUILD.md) and [the v0.0.4 source patch](hotsuma-nx/0.0.4.patch). The source repository contains no ROM, ISO, original audio, textures, game-derived generation caches, or private link objects.

### Controls
B = PS2 Cross, A = Circle, Y = Square, X = Triangle; L/R = L1/R1, ZL/ZR = L2/R2; +/- = Start/Select. Both analog sticks and D-pad supported. Launcher: D-pad selection, A/B changes, Y defaults, + play.

### Texture packs
Enable **Dump Textures**, play the game, and find RGBA PNG files in `textures-dump/`. Upscale or edit a copy and keep the exact file name, aspect ratio and alpha in `textures-hd/`. Enable HD Texture Pack on restart. Disable dumping for normal play: SD writes can cause stalls. Missing, damaged or oversized replacements fall back to the original. Higher resolution and HD packs can reduce FPS.

## Credits and license
Based on [GalvarinoDev/shinobi-hotsuma-vita v0.0.2](https://github.com/GalvarinoDev/shinobi-hotsuma-vita/tree/v0.0.2), pinned to `001ac96ea20015f24e21533950d515484160e988`. Upstream credits include TheRealAfsan's widescreen HUD, PCSX2 widescreen patches, Noto Sans font, FFmpeg and pl_mpeg. See the upstream README for all original attributions. Switch support uses devkitPro/libnx, Mesa and libpng. GPL-3.0; retain the upstream license and third-party notices. The earlier renderer source overlay is retained for historical reference but is superseded by `hotsuma-nx/`.

Shinobi is a trademark of SEGA. You must supply your own legally obtained game data.
