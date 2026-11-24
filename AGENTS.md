# Project: house-party-android

Static recompilation of **House Party** (PC, GOG 1.5.2.14040, Unity 2022.3.62f2, IL2CPP) for Android arm64.
x86-64 modules → C (pcrecomp `generate64`, patched) → clang/NDK, own Win64 runtime (derived from
mewgenics-android), D3D11 via DXVK on Vulkan (planned). No Wine/Box64/emulator.
Status/evidence ledger: `port/RECOMP_STATUS.md`. Never commit game files, `ref/`, `gen/`, `build/`, `work/`.

## Game files
- GOG installers (base + 10 DLCs) extracted with innoextract into `ref/base` (image `hp-extract:1`).
- Shaders exist only for D3D11 (`tools/shader_platforms.py`), so Unity's Vulkan backend is not an option.

## Pipeline (docker image `hp-dev:1` = mewgenics-build image; checkout at /w)
- Rebase (all DLLs link at 0x180000000): `tools/rebase.py ref/src ref/lift <modules> --json ref/lift/layout.json`
  (PE32+ DIR64 support added). Layout: exe 0x140000000, UnityPlayer 0x180000000, GameAssembly 0x181F00000,
  baselib 0x186300000, lib_burst_generated 0x186400000, libzipw 0x186600000.
- Catalog: `tools/pdata_catalog.py ref/lift/<M> work/cat/<M>.txt` (all executable sections - IL2CPP code is in
  section `il2cpp`; exports included).
- Lift: `tools/lift_module.sh <M>` → `gen/<M>/` (generate64 + directcalls + shadowcpu, only changed files replaced).
- Lifter changes in `third_party/pcrecomp` (copied from mewgenics-android): multiple executable sections,
  `cmpxchg16b`/`cmpxchg8b`, `__CxxFrameHandler4` detection (try functions + catch funclets).
- Host build: `tools/build_host.sh` (each module with `-Drecomp_dispatch_table=<M>_dispatch_table` etc.,
  `gen/modules_table.c` from `tools/gen_modules.py`) → `build/host/hphost <game dir> [user dir]`.

## Runtime (`runtime/src`)
modules.c (several lifted PE modules: map + relocate the player's original files at the lift bases, bind
imports between modules, per-module TLS, DllMain/TLS callbacks), core.c (dispatch over all modules, threads,
TEB), k32_*.c, win_extra.c (Winsock fails cleanly, crypto random, COM basics, known folders, file-backed
registry for PlayerPrefs), w32_stubs.c. Unimplemented imports log `[missing] dll!name` once and return 0
(`W64_HARD_IMPORTS=1` stops instead).

## Open (big items)
- eh64.c: multi-module + FuncInfo4 parsing for IL2CPP C# exceptions.
- user32 windowing/messages, DXGI/D3D11 → DXVK bridge (64-bit COM thunks), WASAPI audio, XInput/touch.
- Boehm GC stop-the-world: SuspendThread/GetThreadContext on lifted threads.
