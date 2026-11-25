# House Party (GOG, Unity 2022.3 IL2CPP) → Android — static recompilation status

| Milestone | State |
|---|---|
| M0 analysis | done 2026-11-24: Unity 2022.3.62f2, IL2CPP; D3D11-only shaders; modules and imports listed |
| M1 lift | done: HouseParty 403, UnityPlayer 62,218, GameAssembly 167,936, baselib 1,808, lib_burst_generated 2,024, libzipw 789 functions; 0 lift errors |
| M2 host boot (-batchmode -nographics) | done 2026-11-25: Null gfx device, IL2CPP managed boot, HDRP Medium asset, scenes load/unload, player loop runs 240 s without fault (Galaxy/Vuplex plugins absent -> DllNotFound, handled) |
| M3 graphics (DXVK) | open |
| M4 Android | open |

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
