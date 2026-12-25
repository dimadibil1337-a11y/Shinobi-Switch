# Shinobi Switch — experimental development snapshot

An unofficial Nintendo Switch homebrew adaptation of the PS2 recompilation runtime.
**Not a full game or a ready-to-play download.** This is an experimental
source snapshot, not an independently reproducible release yet. Bring your own
legally obtained USA version of Shinobi (SLUS-20459).

The Windows base is [TheRealAfsan/Shinobi-PS2-Recomp](https://github.com/TheRealAfsan/Shinobi-PS2-Recomp).
The Switch GS work is based on [Anaphygon/un5-nx](https://github.com/Anaphygon/un5-nx)
and [PCSX2](https://github.com/PCSX2/pcsx2). See `base/PINNED-SOURCES.txt`,
`LICENSE` and `licenses/`. This is not an official SEGA or Nintendo project.

## Release status (0.5.4 experimental source)

The latest privately tested build reached gameplay on a Nintendo Switch Lite, but remains noticeably slow and uneven; stable 30 FPS is **not achieved**. A later alternate-runtime experiment was slower. These are development results, not a completed release.

This repository contains the curated 0.3.6 adaptation source baseline plus selected renderer/presentation and IOP experiments through 0.5.3. The 0.5.4 GPU VU1 experiment is documented in [development notes](EXPERIMENTS.md); it is not included as a playable binary or game-specific recompiled program. There is NO ready-to-run NRO here. It cannot yet be independently built all the way from a disc without completing the public EE/VU generation workflow.

## Baseline status (0.3.6)
- Native ARM64 Switch executable and Vulkan / Deko3D rendering experimented with.
- On-demand libnx controller polling independent of rendering, full handheld
  layout, both analog sticks, selectable PS2 positions or Nintendo A/B swap.
- Controller mapping / axes / disconnect and launcher host test: 655,372 checks.
- A private native build was linked and validated. It has not yet been tested
  on a physical Switch with this controller patch. No stable 30 FPS claim.
- GPU VU1 batching is experimental; the public tree contains the generic cache,
  shader and integration sources but not game-derived generated programs.

## Controls
Default PS2 positions: B=Cross, A=Circle, Y=Square, X=Triangle.
Nintendo A Confirm swaps A/B in the whole game. L/R/ZL/ZR, +/-,
both sticks and stick clicks preserve their PS2 equivalents. Launcher's A
confirms and B exits, regardless of selected in-game layout.

## Source layout
`base/` holds the original adaptation patches and build notes, with pinned
upstream revisions. Apply the base patches to the matching open-source
projects first. `runtime/`, `gs/`, `pcsx2/`, and `un5/` contain the later
platform and renderer source overlays. The final controller code replaces
`base/switch/host_sdl.cpp` and adds `switch_pad_input.h`; the launcher
is compiled with the Switch SDK and linked with --wrap=main.

Test just the new portable control logic (no game or SDK needed):

    g++ -std=c++20 -O2 -DSHINOBI_LAUNCHER_VULKAN=1 controller/test.cpp -o /tmp/shinobi-pad-test
    /tmp/shinobi-pad-test

The full native build still requires a public, reproducible EE/VU generation
workflow using the user's own disc, correct devkitPro and dependent pinned
libraries, and locally generated AOT code. The base build notes describe
the private build's prerequisites, not a fully automated release recipe.
The game-derived P17 integration is deliberately not included in this
snapshot. This project does not redistribute NRO binaries containing generated
game code, original game files, disc images, music, or textures.

## License
GPLv3 for the Shinobi adaptation and GPL-3.0-or-later where inherited from
PCSX2. All upstream authors retain their original copyrights. Additional
third-party licenses are preserved under licenses/ and in upstream projects.
