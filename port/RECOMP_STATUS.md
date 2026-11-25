# House Party (GOG, Unity 2022.3 IL2CPP) → Android — static recompilation status

| Milestone | State |
|---|---|
| M0 analysis | done 2026-11-24: Unity 2022.3.62f2, IL2CPP; D3D11-only shaders; modules and imports listed |
| M1 lift | done: HouseParty 403, UnityPlayer 62,218, GameAssembly 167,936, baselib 1,808, lib_burst_generated 2,024, libzipw 789 functions; 0 lift errors |
| M2 host boot (-batchmode -nographics) | done 2026-11-25: Null gfx device, IL2CPP managed boot, HDRP Medium asset, scenes load/unload, player loop runs 240 s without fault (Galaxy/Vuplex plugins absent -> DllNotFound, handled) |
| M3 graphics (DXVK) | done 2026-11-25: D3D11 via DXVK native 1.9.2b; content warning + main menu 3D scene render on host (lavapipe) and Tab S8 Ultra (Adreno 730) |
| M4 Android | playable on the Odin 3 (24 GB, Adreno 830): menu 57–120 fps, intro 51–60 fps, house 39–44 fps (1280×720 HDRP Medium), walking/camera/dialogue/menus by touch, music plays (WASAPI peak ~0.8, 0 blocks short). Tab S8 Ultra (8 GB): reaches the house, swaps (~3 fps), lmkd ends it after minutes |

## Fixes that got the headless boot through (2026-11-25)

- `shell32!DllGetVersion` (Unity: "Unsupported platform." / "Failed to create batch mode window." below shell 5),
  `RtlGetVersion`, `RtlVerifyVersionInfo`, `GetDpiForMonitor`, `AppPolicy*`.
- `VirtualAlloc(NULL, ...)` returns 64 KB-aligned regions (Windows allocation granularity). With 4 KB-aligned
  mmaps Unity's allocator handed out overlapping blocks (reader object constructed over a live archive object).
- Throws out of catch funclets (IL2CPP "Rethrow as TypeInitializationException"): the funclet runs on its own
  stack with return address 0; `es3_eh_throw` now continues in the parent frame with the state of the catch
  block (`catchHigh`) so enclosing try blocks and callers see the exception.
- Debug: `W64_FILES=1` logs every CreateFileW; `W64_EH_TRACE=1` traces throws; run under gdb in `hp-dev:1`
  (lifted functions are named `L_<va>`).

## 2026-11-25: graphics and Android

- DXVK objects are used by the guest directly; `native_call.c` forwards vtable calls (float args, WCHAR
  descriptions and Present special-cased). Lifter gained MMX and psadbw (UnityPlayer image code).
- Tab S8 Ultra: odd render heights (1600x999) broke the compositor's scaling of the swap chain (mosaic);
  sizes are multiples of 16 now. Found with a draw trace (identical CPU data host vs device) and
  render-target dumps (back buffer correct).
- Main menu: Unity pairs DXGI outputs with the window's HMONITOR; a mismatch left Screen.resolutions empty and
  the game's settings set 1x1 (shown as a grey square). One HMONITOR, a display mode list and the DisplayConfig
  API now; borderless window instead of exclusive full screen.
- .NET directory listing needs ntdll NtCreateFile/NtQueryDirectoryFile.
- Input: raw input + window messages from touch/keys, XInput from SDL gamepads and an on-screen pad.
- Audio: WASAPI emulation for FMOD (16-bit stereo, polled) → SDL audio stream.

## 2026-11-25: into the house

- Lifter: packed float compares and bit-string bt* fixed (T-pose); "Arial" for Unity's LegacyRuntime font
  from a system font (menu labels).
- Input: Unity's Input System registers XInput pads only at start-up and after a HID enumeration, which
  ended early because `SetupDiGetClassDevsA` failed; it returns an empty list now and the virtual pad is
  connected from the start. Taps and pad buttons are held for at least two presented frames.
- "Initializing game" never finished: `VuplexWebViewWindows` (Chromium web view plugin) was missing and the
  `DllNotFoundException` stopped the game's initialisation. `runtime/src/vuplex.c` is a stub DLL (no web
  views; WebView_new gives NULL, setters report success).
- Memory (Tab S8 Ultra, 7.4 GB usable): DXVK 1.9 allocated 128 MB chunks per memory type and never freed
  them; a D3D11 device Unity creates only to probe the GPU (kept for the session) held 768 MB. Now 32 MB
  chunks, freed when empty (one spare), resources of 8 MB and more in dedicated allocations: main menu
  GPU memory 2.56 -> 1.72 GB. In the house: ~1.25 GB of live D3D11 resources (render targets ~500 MB at
  1280x800), ~2.0 GB GPU memory in total, plus 4.3-4.9 GB of Unity's own memory, much of it texture data the
  game keeps CPU-readable (~1.2 GB readable textures in the character/clothing/texture bundles).
  Render size default is 1280 wide now.
- Tools: `W64_MEMMAP=<s>` (largest mappings from /proc/self/smaps; `touch <userdir>/quit` sends WM_CLOSE),
  `HP_RESLOG=1|2` (live D3D11 resources by kind, 2 = every target >= 2 MB), `HP_MEMLOG=1` (DXVK device
  memory), `W64_ALLOCLOG=<bytes>` (VirtualAlloc regions with guest callers), `[exc]` log lines (IL2CPP
  exception class + message; first 25, then every 500th), `W64_WATCH`/`W64_PROF` thread states/samples.

## 2026-11-25: playable on the Odin 3

- UI pop-ins (settings menu "did not open", dialogue box a few pixels tall): Unity's unscaled clock comes
  from `IDXGISwapChain::GetFrameStatistics`; DXVK native left `SyncQPCTime` unset, so unscaledTime froze and
  every EekUICanvas inflate animation stayed at ~0 scale. SyncQPCTime = the guest QPC clock now. Found with
  `W64_PEEK` on Unity's TimeManager (icall table in UnityPlayer: names at 0x1818db7a0, functions 16 bytes
  before, same index).
- Frame pacing: DXVK native ignored `SetMaximumFrameLatency` for the waitable object (semaphore raised only
  on Windows); Unity asks for 2, got 1, and CPU and GPU ran strictly one after the other (both ~30 % busy).
  Menu 17-24 -> 50 fps, intro 19 -> 24-28 fps.
- Touch: right-half drags are mouse motion (camera), the pad hides while the game shows a cursor, LS/RS.
- Unity's render thread (no -force-gfx-direct) works but was not faster; the house is bound by the main
  thread (100 % of a core) - next: optimisation of the lifted code.

## 2026-11-25: frame rate in the house (target >= 30 fps on the Odin 3)

- simpleperf (`<profileable shell>`, `simpleperf record --app ch.plum.houseparty --call-graph fp`,
  symbols from the unstripped build/android/libmain.so, work/tools_tmp/kcallers.py/threadchain.py):
  the main thread spent 42 % spinning in sched_yield inside Unity's job system
  (ClothManager.OnEarlyClothUpdate -> JobsUtility.ScheduleParallelForTransform -> fence wait) while one
  job worker was 100 % busy in UnityPlayer's libvpx 1.3.0 VP8 decoder (hand-written MMX/SSE assembly at
  0x180001000-0x180016000, lifted to C) decoding the TV video.
- runtime/src/vp8native.c replaces the VP8 decoder interface (vpx_codec_vp8_dx_algo at 0x181aa6f20:
  init/destroy/get_si/decode/get_frame/controls - reached through the iface pointers, so dispatch
  overrides suffice) with native libvpx 1.15 (tools/build_libvpx.sh, NEON, 4 threads). Decoded planes are
  handed over as they are (identity-mapped memory) in the game's vpx_image_t layout.
  Intro scene 30 -> ~90 fps.
- DXVK: host-visible (staging) allocations no longer dedicated - a vkAllocateMemory per upload showed up
  as ~5 % kgsl ioctls on the main thread.
- `-O2 -march=armv8.2-a` for lifted code (`tools/build_android_so.sh`, `CMakeLists.txt`).
- `UnityPlayer/recomp_funcs_0039` removed from `config/o0_host.txt` (compiles at `-O2` in 42 s; previously
  compiled at `-O0`, costing 12.0 % of the main thread in CommandBuffer/GfxDevice copy loops).
- `GetLogicalProcessorInformationEx_` (`runtime/src/win_extra.c`): implemented `RelationGroup` (rel == 4),
  which Unity's CPU-count helper (`0x1809e8870`) queries. Without it, Unity fell back to 1 core (only 1
  JobQueue worker thread, 2 PhysX workers, main thread spent 20.9 % helping run Cloth/Burst jobs). With it,
  PhysX spawns 8 workers and Unity spawns 7 active job workers on the Odin 3.
- `VirtualQuery_` (`runtime/src/k32_sync.c`) fast-pathed via loaded modules + `g_vregs` + hand-rolled hex
  parser for `/proc/self/maps` fallback (was 1.6 % of main thread in `sscanf`). `SetWaitableTimer_` reuses
  one persistent thread per timer instead of calling `pthread_create` on every arm.
- Dropped `-force-gfx-direct` from `android_main.c` default args so Unity's render thread handles
  D3D11/DXVK submission off the main thread.
- Measured on Odin 3 (1280×720, HDRP Medium, default args, 0.1.2): main menu 57–120 fps, intro 51–60 fps,
  living room & hallway in the house **38.9–43.5 fps** (steady ~40 fps), audio clean (0 short blocks).
- Background/resume fix (0.1.3): handle `SDL_EVENT_WILL_ENTER_BACKGROUND` / `DID_ENTER_FOREGROUND`
  synchronously via `SDL_AddEventWatch` (detaching `ANativeWindow` before `surfaceDestroyed` returns),
  track surface generation in `hp_wsi.cpp`, and patch DXVK `Presenter::recreateSwapChain` /
  `D3D11SwapChain::SynchronizePresent` (`gfx/dxvk/prepare.py`) to recreate `VkSurfaceKHR` on a new
  `ANativeWindow` and treat transient `SURFACE_LOST` as occluded instead of failing `Present` (`E_FAIL`).
- SAF ZIP64 importer + low-RAM mode (0.1.4):
  - `GameImporter.java` replaces `java.util.zip.ZipFile` with a pure-Java `FileChannel` ZIP/ZIP64 central-
    directory reader (`STORED` + `DEFLATED`, ZIP64 EOCD + `0x0001` extra fields) that reads directly from
    the SAF `ParcelFileDescriptor` without re-opening `/proc/self/fd/N` (fixes `EACCES` under scoped storage
    when picking ZIPs from `/sdcard/recomp`). `Launcher.java` now uses weighted buttons so all three buttons
    remain visible on narrow screens. Verified end-to-end on Android 14 (121 MB ZIP64 in `/sdcard/recomp`:
    unpacked, SHA-256 verified all 3 modules, deleted source ZIP via `DocumentsContract.deleteDocument`).
  - Automatic low-RAM mode on devices with ≤ 9 GB physical RAM (12+ GB devices unchanged): `HouseActivity.java`
    caps render width to 960 px, `android_main.c` sets Very-Low/Eighth-Res first-start defaults
    (`QualityV1.3=0`, `TextureQualityV1.3=0`, shadows/AO/fog/reflections/mirrors/bloom/AA off), and
    `k32_sync.c` backs `VirtualAlloc(NULL, >= 64 KB)` from the 64 KB-aligned `memfd` arena (`fallocate`
    hole-punch on `MEM_DECOMMIT`). Verified on Galaxy Tab S8 Ultra (8 GB): `RssAnon` dropped from 4.3–4.9 GB
    to 81–421 MB (~4.08 GB in `/memfd:w64heap`), menu 25–49.8 fps, intro 8.2–9.3 fps, but Unity's total house
    working set (~4.1 GB heap + ~1.5 GB GPU) still exceeds 7.4 GB usable RAM and triggers `lmkd` during house
    load; 12+ GB RAM remains required for stable gameplay in the house.
  - Verified on Odin 3 (24 GB, 0.1.4): low-RAM mode stays inactive (`1280×720`, kitchen/living room 39–43.6 fps);
    in-house **Save & Load** verified end-to-end (saved `11_25_2026-0440_0h 2m 13s.save` [988 KB] under
    `AppData/LocalLow/Eek/House Party/Saves/`, cold force-stop & relaunch, loaded via `LOAD GAME` back to exact
    backyard firepit position at **46.5 fps**).
