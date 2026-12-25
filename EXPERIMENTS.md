# Later experimental work

The primary baseline was tested on a Switch Lite. Build 0.5.4's optional GPU VU1 branch gave no noticeable improvement in the physical user test. The alternate 0.1.0 reconstruction test was reported significantly slower. Do not interpret host benchmark gains, compositor presents or generated frames as unique playable FPS.

## Reusable, source-only experiments included

- 0.5.1: optional upstream IOP worker, marker selection and read-only frame timing wrapper. Its host unit harness mocks the original calls; it is not a game benchmark.
- 0.5.2: real scene sampling and bounded presentation pacing, including separate source and submitted RGB checks. Scene sampling is a proxy, not a physical scanout measurement.
- 0.5.3: per-swapchain-image presentation semaphores (Vulkan WSI ownership) and FIFO pacing. A prior host Vulkan validation exercise completed 600 presents with zero validation errors; not a Switch FPS claim.
- 0.5.4: private GPU VU1 grouped math experiment passed differential host checks but the user reported no noticeable physical improvement. Game-derived AOT programs, binary archives and the specialized private microcode experiment are not published.

The folders in `later-experiments/` are separate incremental source snapshots, **not an overlay stack that is guaranteed to compile together**. Use their version history to guide further integration and test with your own legally obtained game data. Original upstream sources and license notices are referenced in the main README and `base/PINNED-SOURCES.txt`.

## Host checks

Run the portable controller test from the main README, or:
```sh
g++ -std=c++20 -O2 later-experiments/0.5.2/test52.cpp -o /tmp/shinobi-pace-test
/tmp/shinobi-pace-test
```

The 0.5.3 WSI executable requires Vulkan headers, the loader, a headless-compatible driver and validation layers. Do not count results as console FPS.
