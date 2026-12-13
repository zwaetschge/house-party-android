# Third-Party Notices

This repository contains clean-room runtime, JIT, graphics bridge, and Android launcher code.
No copyrighted game files, assets, or lifted game code from *House Party* are included.

The following open-source projects are used by the build and/or runtime:

## Cranelift (`cranelift-codegen`, `cranelift-frontend`)
- License: Apache-2.0 WITH LLVM-exception
- Source: https://github.com/bytecodealliance/wasmtime

## `iced-x86`
- License: MIT
- Source: https://github.com/icedland/iced

## SDL3 (`SDL3-3.2.12`)
- License: zlib License
- Source: https://github.com/libsdl-org/SDL

## DXVK Native (`1.9.2b`)
- License: zlib/libpng License
- Source: https://github.com/Joshua-Ashton/dxvk-native

## `libvpx` (`v1.15.0`)
- License: BSD-3-Clause
- Source: https://chromium.googlesource.com/webm/libvpx

## `libadrenotools`
- License: BSD-2-Clause
- Source: https://github.com/bylaws/libadrenotools

## On-Demand Vulkan Drivers (`Droid-Deck/Drivers` — `DD-Turnip-Emu`)
- Not bundled in the APK or repository. Optionally downloaded on-device by the user at runtime
  from https://github.com/Droid-Deck/Drivers with SHA-256 verification and full upstream
  `NOTICE` / `LICENSES/` preservation.
- Upstream Mesa / Turnip license: MIT / GPL-3.0 (see driver package `LICENSES/`).
