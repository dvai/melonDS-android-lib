# Building melonDS HD

The SaveDeck adapter targets Android 8.0 (API 26) or later on ARM64. It
builds against the parent directory of this folder. The SaveDeck app,
a separate backend download and game files are all unnecessary for the build.

## Build

Install the Android SDK with NDK 27.2.12479018 and CMake 3.22.1. Use a
Bash shell with Python 3 and set `ANDROID_HOME` to the SDK directory.
From the root of the checkout, run

```sh
bash melonds-hd/build.sh
```

The shared library is written to
`melonds-hd/build/arm64-v8a/melondsds_hd_libretro_android.so`.
In a Git checkout, the script also creates a ZIP alongside it containing
the library and the tracked source files under `source/`. To rebuild,
extract the ZIP, change into `source/` and run the same build command.

## Frontend integration

- Supply a DS game in memory. Both 256 × 192 screens are stacked vertically,
  with touch input mapped to the lower screen. The frontend manages layout,
  battery saves (SRAM) and save slots.
- Use the `melonds_opengl_resolution` core option with a value of `1`, `2`,
  `3` or `4`. OpenGL ES 3.2 defaults to 2×. Software rendering stays at 1×.
- This adapter supports DS mode only. DSi, external BIOS, microphone,
  multiplayer, cheats and Slot-2 are unsupported.

## Changes to the backend

The base is [5462f4e](https://github.com/SapphireRhodonite/melonDS-android-lib/commit/5462f4ec4b9c7e4154af534efbd06b99eb9db8b9),
as selected by WatermelonDS 5545a75. The following changes from the
SaveDeck build are applied directly to the source in this fork.

- [GPU compositor](../src/GPU_OpenGL_shaders.h) outputs RGB because the
  frontend reads RGBA directly.
- [JIT allocation](../src/ARMJIT_Global.cpp) uses anonymous mappings on
  Android and skips the fault handler. The [adapter](bridge.cpp) disables
  FastMemory and turns off JIT if executable mapping is unavailable.
- [Memory mapping](../src/ARMJIT_Memory.cpp) falls back to anonymous
  memory if the shared mapping fails.

## Device smoke test

With `adb` on PATH and one authorized ARM64 device supporting OpenGL ES 3.2
(or `ANDROID_SERIAL` set), run the following after building.

```sh
bash melonds-hd/smoke.sh
```

The test uses an EGL pbuffer and a small in-memory DS program. It checks
1×–4× rendering, both LCDs, audio callbacks, state round trips, reset and
software fallback. It does not install an app or open user ROMs.
Before distribution, also test touch corners after swapping screens,
SRAM, save/load and context recreation on devices with and without GLES 3.2.

## License

The adapter is licensed under [GPL-3.0-or-later](../LICENSE). The reduced
[libretro API header](libretro.h) retains its [MIT notice](THIRD_PARTY_NOTICES.md).
See the individual upstream files for their copyright and license notices.
