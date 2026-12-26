# Hotsuma NX 0.0.4 — build

## Prerequisites
- Linux build environment, Python 3, host compiler, devkitPro devkitA64 + libnx, Switch Mesa EGL/GL, glad, FFmpeg and supporting portlibs (dav1d, zlib, bzip2, xz, libpng).
- Your own NTSC-U Shinobi disc dump and extracted **SLUS_204.59**.
- Follow the upstream [v0.0.2 README](https://github.com/GalvarinoDev/shinobi-hotsuma-vita/tree/v0.0.2#building-from-source) for the initial PC build dependencies, including its FFmpeg setup.

## 1. Prepare and generate locally

Clone the upstream source (not this repository's legacy renderer) and pin the commit:

```sh
git clone --branch v0.0.2 https://github.com/GalvarinoDev/shinobi-hotsuma-vita.git Hotsuma
cd Hotsuma
git checkout 001ac96ea20015f24e21533950d515484160e988
mkdir -p disc
# Copy your own SLUS_204.59 into disc/, then:
export SHINOBI_ISO=/absolute/path/to/your/disc.iso
# Complete upstream FFmpeg setup, then generate EE and VU code using your disc:
J=8 bash tools/fresh.sh
```

The upstream workflow runs the PC build to collect VU images. It can take about an hour. It produces `gen/`, `vu/`, `host/kftrs.h`, `host/kco_gen.h`, `host/kpk_gen.h`, and `host/vurec*.c`. Do not distribute these game-derived generated files.

## 2. Apply the Switch source patch and build

Download `0.0.4.patch` from this repository's `hotsuma-nx/` folder to a separate path. In the upstream checkout:

```sh
git apply --check /absolute/path/to/0.0.4.patch
git apply /absolute/path/to/0.0.4.patch
export DEVKITPRO=/opt/devkitpro
JOBS=8 bash mk-nx.sh
```

Result: `build/nx/Hotsuma-NX.nro`. Keep this locally generated game-specific build private. The public patch has been applied successfully to a clean v0.0.2 checkout; we used locally captured VU programs for the benchmark, so the exact full generation plus build on a third-party machine is not independently verified.

## 3. Capture additional VU images (optional)
During a normal Switch run, copies of encountered VU images are written to `vu-a/` and `vu-b/` in the Hotsuma-NX directory. Copy those **private, game-derived** captures to your own build machine, merge them with the existing local `vu/`, and regenerate:

```sh
python3 -I tools/vumerge.py vu /path/to/captures/vu-a/vuimg_*.bin /path/to/captures/vu-b/vuimg_*.bin
python3 -I tools/vurec.py host/vurec.c vu/vuimg_*.bin
python3 -I tools/vurec.py host/vurec_neon.c --neon vu/vuimg_*.bin
python3 -I tools/mkvugen.py
JOBS=8 bash mk-nx.sh
```

## 4. Install
Copy the NRO and your own `disc.iso` to `/switch/Hotsuma-NX/` on the SD card. Launch in title override mode. Logs are `hotsuma.log` and `errors.log`. Use the default 960×544 and original filters to establish performance first.

## Desktop tests
With a desktop Mesa EGL driver and the SDK headers available:
```sh
python3 nx/test_framegen.py
DEVKITPRO=/opt/devkitpro python3 nx/test_presentation.py
```
