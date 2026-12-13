# House Party — Android-Kompatibilitätsport (`arm64-v8a`)

*English: [README.md](README.md)*

Spiele deine eigene PC-Kopie von **House Party** (Unity `2022.3.62f2` IL2CPP, Win64, Direct3D 11) nativ auf Android `arm64-v8a` — wahlweise über den Clean-Room On-Device Cranelift ARM64 Lazy JIT oder per eigenem lokalem Self-Build AOT, mit DXVK Native über Vulkan. Kein Wine, kein Box64, keine urheberrechtlich geschützten Spieldaten enthalten.

## Zwei Editionen (Dual-Mode)

| Edition | Bezug | Inhalt |
| :--- | :--- | :--- |
| **Clean-Room Lazy JIT** (`v0.2.0-lazy`, Standard GitHub-Release-APK, ~15 MB) | Download über **GitHub Releases** oder selbst bauen mit `./build.sh --lazy` | **0 geliftete Spielsymbole / 0 Spiel-Assets.** Kompiliert deine eigenen Win64-PE-Module direkt auf dem Gerät per Cranelift ARM64 JIT in einen ASLR-sicheren Disk-Cache (`user/jit_cache/`), inklusive Win64-C++-EH4-Unwinding und nativem NEON-`libvpx`-VP8-Videodecoder. |
| **Self-Build Expert AOT** | Lokal selbst bauen mit `./build.sh "/pfad/zu/House Party"` | Übersetzt alle 6 Win64-PE-Module deiner eigenen PC-Installation vorab statisch nach ARM64-C-Code für maximale CPU-Leistung. |

## Funktionen
- **Zweisprachiger Launcher (DE / EN)**: Folgt automatisch der Android-Systemsprache.
- **3-Wege-Spieldaten-Import**: SAF-Ordnerauswahl (*Ordner wählen*), ZIP/ZIP64-Datenpaket (*Datenpaket wählen*), sowie automatische Erkennung im internen Speicher, auf microSD (`Android/data/ch.plum.houseparty/files/game`) und im OBB-Ordner (`Android/obb/ch.plum.houseparty/`).
- **On-Demand Vulkan-Treiber-Manager (`Droid-Deck/Drivers`)**: 1-Tap-Download/-Update für **`DD-Turnip-Emu`** inkl. SHA-256-Prüfung, `meta.json` `minApi`- & ELF-`PT_LOAD`-Page-Size-Prüfung sowie Import eigener Adrenotools-`.zip`/`.so`-Treiber per SAF. Im Modus *Auto* wird auf Adreno 6xx/7xx/8xx `DD-Turnip-Emu` bevorzugt und auf Mali/Immortalis/Xclipse System-Vulkan genutzt — mit automatischem `.vk_boot_pending`-Crash-Guard.
- **Steuerung & Gyro Aiming**: Native Xbox-/XInput-Controller-Unterstützung (AYN Odin, Bluetooth/USB-Gamepads), automatisch ausblendendes Touch-Overlay (Menü-Taps werden immer durchgereicht) und optionales **Gyro Aiming** (*Aus | L2/LT halten | Immer an*, einstellbare Empfindlichkeit & Y-Invertierung, orientierungsabhängig via `Sensor.TYPE_GYROSCOPE`).
- **Einstellungen, Spielstände & Diagnose**: Auflösung (`540p | 720p | 900p | Nativ`), Grafik-Preset (`Niedrig | Mittel | Hoch`), FPS-Limit (`30 | 60 | Offen`), Spielstand-Export/-Import (`.zip` via SAF), Cache leeren (JIT + DXVK) sowie **Log kopieren (100 Zeilen)** & **Log für GitHub exportieren** mit Diagnose-Header.

## Voraussetzungen & verifizierte Leistung
- Deine eigene 64-Bit-PC-Kopie von **House Party** (GOG `1.5.2.14040` verifiziert; DLCs optional).
- Ein `arm64-v8a`-Android-Gerät (Android 10+ / API 29+) mit Vulkan 1.1+ und **empfohlen 12 GB+ RAM** (das Spiel benötigt ~5–7 GB RAM; Geräte mit 8 GB swappen stark und können von Android beendet werden).
- **Verifiziert auf AYN Odin 3** (Snapdragon 8 Elite / Adreno 830, 24 GB RAM, Android 15, `1280×720`, Mittel, `DD-Turnip-Emu v1.5.0` Mesa 27.0.0-devel):
  - **Clean-Room Lazy JIT (`v0.2.0-lazy`, 15-MB-APK, 0 geliftete Symbole)**: Hauptmenü **50–52 FPS**, Intro/TV-Sequenz **30–37 FPS** (mit nativem NEON-`libvpx`-VP8-Videodecoder), im 3D-Haus **~18–35 FPS** (56.744 Funktionen im Disk-Cache `user/jit_cache/` für schnelle Folgestarts; Home/Resume sauber verifiziert).
  - **Self-Build Expert AOT**: Hauptmenü **57–120 FPS**, Intro **51–60 FPS**, im Haus **39–44 FPS**.
- **Hinweis für Adreno 830**: Sowohl `DD-Turnip-Emu v1.5.0` (Auto) als auch System-Vulkan funktionieren; falls bei experimentellen Adreno-8xx-Turnip-Builds vereinzelt kleine HDRP-Bloom-/Glas-Artefakte auftreten, einfach im Launcher auf **Vulkan-Treiber → System** umschalten.

## Selbst bauen

```bash
# 1. Clean-Room Lazy JIT APK (keine PC-Spieldaten nötig)
./build.sh --lazy

# 2. Self-Build Expert AOT APK (mit deiner eigenen lokalen PC-Kopie)
./build.sh "/pfad/zu/House Party"
```

## Bekannte Einschränkungen
- In-Game-Webseiten (`VuplexWebViewWindows.dll` / Chromium) sind deaktiviert.
- GOG-Galaxy-Erfolge und Cloud-Saves sind offline gestubbt.

## Lizenz & Rechtliches
Der Quellcode dieses Repositories steht unter der [MIT-Lizenz](LICENSE). Hinweise zu Drittanbieter-Komponenten siehe [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). *House Party* ist ein eingetragenes Warenzeichen von Eek! Games, LLC; dieses Projekt ist ein unabhängiger Clean-Room-Kompatibilitätsport ohne Spieldateien.
