# House Party – static recompilation for Android

*(Deutsch weiter unten)*

The PC version of **House Party** (GOG 1.5.2.14040, Unity 2022.3 IL2CPP) running natively on Android arm64:
the game's x86-64 code (HouseParty.exe, UnityPlayer.dll, GameAssembly.dll and its native plugins) is
translated to C ahead of time and compiled for ARM. Direct3D 11 runs on Vulkan through DXVK. No emulator,
no Wine, no Box64. **No game data is included** – you need your own copy of the game.

## What you need
- Your own GOG installation of House Party **1.5.2.14040** (the DLCs are optional). The launcher checks
  HouseParty.exe, UnityPlayer.dll and GameAssembly.dll by SHA-256.
- An arm64 Android device with Vulkan 1.1 and **a lot of RAM**: the game needs about 5–7 GB.
  - Tested: AYN Odin 3 (Snapdragon 8 Elite, 24 GB): main menu 57–120 fps, intro 51–60 fps, in the house ~39–44 fps (1280×720).
  - Galaxy Tab S8 Ultra (8 GB): reaches the house, but swaps heavily (~3 fps) and Android ends the
    game after a few minutes. Devices with 8 GB are too small for this game.

## Installing the game data
Start the app and use **"Ordner wählen"** to pick the game folder (the one with
HouseParty.exe, UnityPlayer.dll, GameAssembly.dll and HouseParty_Data), use **"Datenpaket (ZIP) wählen"**
to unpack a ZIP/ZIP64 data pack (e.g. from `/sdcard/recomp`), or copy that folder's contents to
`Android/obb/ch.plum.houseparty/`.

## Controls
- Touch: tap = mouse click (menus, dialogue). In the game an on-screen pad appears: left stick walks,
  dragging in the right half turns the camera, A/B/X/Y, LB/RB/LT/RT, LS (crouch), RS (grab), Back/Start.
  While the game shows a mouse cursor (menus, dialogue choices) the pad steps aside. The "Pad" chip hides it.
- A gamepad (or the Odin's built-in controls) works as an Xbox controller.

## Known limitations
- In-game web pages (Vuplex/Chromium) are not available.
- GOG Galaxy (achievements, cloud saves) is not available.
- In the house the main thread is the limit (~39–44 fps on a Snapdragon 8 Elite at 1280×720).

## Building
See `AGENTS.md` (pipeline, Docker images, debug switches) and `port/RECOMP_STATUS.md` (what was fixed and
how). The build needs your own game files to lift the modules (`ref/`, never committed).

---

# House Party – statische Rekompilierung für Android

Die PC-Version von **House Party** (GOG 1.5.2.14040, Unity 2022.3 IL2CPP) läuft nativ auf Android arm64:
der x86-64-Code des Spiels wird vorab nach C übersetzt und für ARM kompiliert, Direct3D 11 läuft über
DXVK auf Vulkan. Kein Emulator, kein Wine, kein Box64. **Keine Spieldaten enthalten** – du brauchst
deine eigene Kopie.

- Benötigt: eigene GOG-Installation **1.5.2.14040** (DLCs optional) und ein Gerät mit **viel RAM**
  (das Spiel braucht 5–7 GB). Getestet: Odin 3 (24 GB) – Menü 57–120 fps, Intro 51–60 fps, im Haus ~39–44 fps. Auf dem
  Tab S8 Ultra (8 GB) reicht der Speicher nicht.
- Spieldaten: in der App „Ordner wählen“ oder „Datenpaket (ZIP) wählen“ (z. B. aus `/sdcard/recomp`), oder
  den Spielordner nach `Android/obb/ch.plum.houseparty/` kopieren.
- Steuerung: Tippen = Mausklick; im Spiel virtuelles Pad (linker Stick laufen, rechts wischen = umschauen),
  in Menüs blendet es sich aus. Gamepads funktionieren als Xbox-Controller.
- Nicht verfügbar: Webseiten im Spiel (Vuplex), GOG Galaxy.
