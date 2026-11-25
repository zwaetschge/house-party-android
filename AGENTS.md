# Project: house-party-android

Static recompilation of **House Party** (PC, GOG 1.5.2.14040, Unity 2022.3.62f2, IL2CPP) for Android arm64.
x86-64 modules → C (pcrecomp `generate64`, patched) → clang/NDK, own Win64 runtime (derived from
mewgenics-android), Direct3D 11 through DXVK native on Vulkan. No Wine/Box64/emulator.
Status/evidence ledger: `port/RECOMP_STATUS.md`. Never commit game files, `ref/`, `gen/`, `build/`, `work/`,
APKs, `.so` files or keystores.

## Game files
- GOG installers (base + 10 DLCs) extracted with innoextract into `ref/base` (image `hp-extract:1`).
- Shaders exist only for D3D11 (`tools/shader_platforms.py`), so Unity's Vulkan backend is not an option.

## Pipeline (docker images: `hp-dev:1` = mewgenics build image, `hp-gfx:1` = + Vulkan/lavapipe/Xvfb/glslang; /w)
- Rebase (all DLLs link at 0x180000000): `tools/rebase.py ref/src ref/lift <modules> --json ref/lift/layout.json`.
  Layout: exe 0x140000000, UnityPlayer 0x180000000, GameAssembly 0x181F00000, baselib 0x186300000,
  lib_burst_generated 0x186400000, libzipw 0x186600000.
- Catalog: `tools/pdata_catalog.py ref/lift/<M> work/cat/<M>.txt` (all executable sections).
- Lift: `tools/lift_module.sh <M>` → `gen/<M>/` (generate64 + directcalls + shadowcpu, only changed files replaced).
  UnityPlayer ~20 min, GameAssembly much longer. Lifter patches: `tools/patches/pcrecomp-houseparty.patch`
  (multiple exec sections, cmpxchg16b, FH4 EH, bnd/notrack prefixes, MMX, SSE2 psadbw).
- DXVK: `tools/build_dxvk.sh host|android` (prepares DXVK native 1.9.2b from `third_party/dxvk-native` with
  `gfx/dxvk/prepare.py`, built-in shaders, static lib).
- Host: `tools/build_host.sh` → `build/host/hphost <game dir> [user dir]`; headless boot `tools/hostrun.sh`,
  graphics under Xvfb + lavapipe `tools/hostrun_gfx.sh <name> <secs> -e ...` (screenshots in work/shots;
  lavapipe is ~1 fps, needs `HP_DXVK_NO_HEAP_BUDGET=1` for the menu).
- Android: `tools/build_android_so.sh` (NDK, all modules + runtime + DXVK + SDL3 → jniLibs), then
  `android/gradlew assembleRelease` with the shared debug keystore mounted at /root/.android/debug.keystore.

## Runtime (`runtime/src`)
modules.c (lifted PE modules mapped from the player's files), core.c (dispatch; host code addresses →
native_call.c), native_call.c (guest calls into DXVK COM objects, d3d11/dxgi entry points, DXVK hooks),
k32_*.c, user32.c (windows, messages, raw input, display modes + DisplayConfig, scripted input `W64_INPUT`),
wasapi.c (Core Audio for FMOD → SDL audio sink), xinput.c, win_extra.c/win_more.c (registry for PlayerPrefs,
COM basics, the long tail), eh64 (FH3/FH4 C++ EH incl. throws out of catch funclets).
gfx/hp_d3d11.cpp: device/factory creation, float-arg and WCHAR-desc methods, Present, D3D trace/dump tools.
android/native/android_main.c: SDL3 window → DXVK WSI (gfx/dxvk/hp_wsi.cpp), touch/keys/gamepads, audio sink.

## Debug switches (env; on Android via `setprop debug.hp.env "A=1;B=2"`, max 91 chars)
W64_TRACE, W64_EH_TRACE, W64_FILES, W64_WAITLOG, W64_LOGTRAP="text" (guest stack when the game logs it),
HP_D3DTRACE=a-b (per-draw data hashes), HP_D3DDUMP=frame:a-b (render-target dumps → work/raw2png.py),
HP_DXVK_LOG=2, HP_RP_MODE, HP_DXVK_EDS=0, HP_DXVK_ADRENO_SIM=1 (host: lavapipe without the Adreno 730's features),
memory: W64_MEMMAP=<s> (smaps report; `touch <userdir>/quit` closes the game), HP_RESLOG=1|2, HP_MEMLOG=1,
HP_DXVK_CHUNK_MB, W64_ALLOCLOG=<bytes>, W64_WATCH=<s>, W64_PROF=1.

## Known device facts
- Render sizes must be multiples of 16 (odd swap chain height → mosaic on the Tab S8 Ultra).
- One HMONITOR for user32 and DXGI (Unity pairs them; otherwise no Screen.resolutions → game picks 1x1).
- Game data on the device must be writable by the app (the game creates Mods/Languages/... folders).
- Memory: the game needs ~7 GB on Android (Unity keeps ~1.2 GB of readable character textures on the CPU);
  8 GB devices swap heavily and lmkd kills it in the house. Test on the Odin 3 (24 GB).
