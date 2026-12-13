# House Party — Android Compatibility Port (`arm64-v8a`)

*Deutsch: [README.de.md](README.de.md)*

Run your own PC copy of **House Party** (Unity `2022.3.62f2` IL2CPP, Win64, Direct3D 11) natively on Android `arm64-v8a` using a clean-room on-device Cranelift ARM64 JIT (or an optional local Self-Build AOT compilation) and DXVK Native over Vulkan. No Wine, no Box64, no copyrighted game files included.

## Two Editions (Dual-Mode)

| Edition | How to get it | Contents |
| :--- | :--- | :--- |
| **Clean-Room Lazy JIT** (`v0.2.0-lazy`, default GitHub Release APK, ~15 MB) | Download from **GitHub Releases** or build via `./build.sh --lazy` | **0 lifted game symbols / 0 game assets.** Compiles your own Win64 PE modules on-device via Cranelift ARM64 JIT into an ASLR-safe persistent disk cache (`user/jit_cache/`), with full Win64 C++ EH4 unwind support and native NEON `libvpx` VP8 video acceleration. |
| **Self-Build Expert AOT** | Build locally via `./build.sh "/path/to/House Party"` | Statically lifts all 6 Win64 PE modules from your own PC installation into native ARM64 C code for maximum CPU throughput on lower-clocked devices. |

## Features
- **Bilingual Android Launcher (EN / DE)**: Automatically follows your Android system language.
- **3-Way Game Data Import**: SAF folder picker (*Choose Folder*), ZIP/ZIP64 pack extractor (*Choose Data Pack*), and automatic internal + microSD (`Android/data/ch.plum.houseparty/files/game`) + OBB (`Android/obb/ch.plum.houseparty/`) discovery.
- **On-Demand Vulkan Driver Manager (`Droid-Deck/Drivers`)**: 1-tap downloader/updater for **`DD-Turnip-Emu`** with SHA-256 verification and `meta.json` `minApi` + ELF `PT_LOAD` page-size pre-flight checks, plus custom Adrenotools `.zip`/`.so` import via SAF. Auto mode prefers `DD-Turnip-Emu` on Adreno 6xx/7xx/8xx and System Vulkan on Mali/Immortalis/Xclipse, with an automatic `.vk_boot_pending` crash-guard fallback.
- **Controls & Gyro Aiming**: Native Xbox/XInput hardware controller support (AYN Odin, Bluetooth/USB pads), auto-hiding on-screen touch pad (passes menu taps through), and optional **Gyro Aiming** (`Off | Hold L2/LT | Always On`, adjustable sensitivity & Y-axis inversion, orientation-aware `Sensor.TYPE_GYROSCOPE`).
- **Settings, Saves & Diagnostics**: Resolution (`540p | 720p | 900p | Native`), Graphics Preset (`Low | Medium | High`), FPS Cap (`30 | 60 | Uncapped`), Save Export/Import (`.zip` via SAF), Clear JIT & DXVK Cache, and **1-Tap Copy Log** + **Export Log (GitHub)** with a structured diagnostic header.

## Requirements & Verified Performance
- Your own 64-bit PC copy of **House Party** (GOG `1.5.2.14040` verified; DLCs optional).
- An `arm64-v8a` Android 10+ (API 29+) device with Vulkan 1.1+ and **12 GB+ RAM recommended** (House Party uses ~5–7 GB RAM in-game; 8 GB devices swap heavily and may be terminated by Android).
- **Verified on AYN Odin 3** (Snapdragon 8 Elite / Adreno 830, 24 GB RAM, Android 15, `1280×720`, Medium preset, `DD-Turnip-Emu v1.5.0` Mesa 27.0.0-devel):
  - **Clean-Room Lazy JIT (`v0.2.0-lazy`, 15 MB APK, 0 lifted symbols)**: Main Menu **50–52 FPS**, Intro/TV Cutscene **30–37 FPS** (with native NEON `libvpx` VP8 video decode), In-House 3D **~18–35 FPS** (56,744 functions cached to disk in `user/jit_cache/` for fast subsequent launches; clean Home/Resume verified).
  - **Self-Build Expert AOT**: Main Menu **57–120 FPS**, Intro **51–60 FPS**, In-House **39–44 FPS**.
- **Note on Adreno 830**: Both `DD-Turnip-Emu v1.5.0` (Auto) and System Vulkan work cleanly; if you notice minor HDRP refraction/bloom glitches on experimental Adreno 8xx Turnip builds, switch **Vulkan Driver → System** in the launcher.

## Building from Source

```bash
# 1. Clean-Room Lazy JIT APK (no PC game files required)
./build.sh --lazy

# 2. Self-Build Expert AOT APK (uses your own local PC copy)
./build.sh "/path/to/House Party"
```

## Known Limitations
- In-game web pages (`VuplexWebViewWindows.dll` / Chromium) are stubbed.
- GOG Galaxy achievements / cloud saves are offline-stubbed.

## License & Legal
Source code in this repository is licensed under the [MIT License](LICENSE). See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for third-party open-source attributions. *House Party* is a trademark of Eek! Games, LLC; this project is an independent clean-room compatibility port and contains zero game assets or copyrighted binaries.
