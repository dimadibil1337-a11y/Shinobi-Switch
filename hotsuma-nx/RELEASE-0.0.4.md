# Hotsuma NX 0.0.4 — direct Switch source release

A new native Switch backend, based on Hotsuma Vita v0.0.2, replaces the previous slow renderer path.

- 59.94 source GS picture submissions/s over the final 90 seconds of a stock Switch Lite run of 0.0.3-VU10; no interpolation during that interval.
- 0.0.4 adds the crimson launcher, corrected 16:9 option, four internal resolutions, texture filtering, fog quality, adaptive frame generation, top-right separate source/FG FPS display, PNG texture dumping and HD replacement.
- Desktop Mesa tests: render target scaling and readback, HUD state restore, real frame preservation and motion midpoint; PNG roundtrip and invalid texture fallback tested.
- The new optional graphics modes and a complete playthrough still need console validation.

## Build
Use `hotsuma-nx/BUILD.md` and `hotsuma-nx/0.0.4.patch` from this source release. You must compile locally from your own USA Shinobi disc (SLUS-20459). No NRO containing recompiled game code, ROM, BIOS, disc image, original assets or music are distributed.

Credits: GalvarinoDev's Hotsuma Vita, TheRealAfsan, PCSX2 patches, and the original libraries and contributors. GPL-3.0; see upstream notices.
