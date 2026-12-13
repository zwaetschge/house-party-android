#!/usr/bin/env bash
# Reproducible Dual-Mode APK builder for House Party Android (arm64-v8a):
#   ./build.sh --lazy                        -> Clean-Room Lazy JIT APK (0 lifted symbols; no PC files required)
#   ./build.sh "/path/to/House Party"        -> Self-Build Expert AOT APK (lifts your own PC copy locally)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
IMAGE="${HP_BUILD_IMAGE:-ninah-gfx:1}"

usage() {
  cat <<'EOF'
Usage:
  ./build.sh --lazy                   Build Clean-Room Lazy JIT APK (no PC game files needed)
  ./build.sh "/path/to/House Party"   Build Self-Build Expert AOT APK from your own PC copy

Optional env:
  HP_KEYSTORE / HP_KEYSTORE_PASSWORD / HP_KEY_ALIAS / HP_KEY_PASSWORD
  HP_BUILD_IMAGE (default: ninah-gfx:1)
EOF
}

if [[ "${1:-}" == "-h" || "${1:-}" == "--help" || $# -eq 0 ]]; then
  usage
  exit 0
fi

MODE="lazy"
GAME_DIR=""
if [[ "$1" == "--lazy" ]]; then
  MODE="lazy"
else
  MODE="aot"
  GAME_DIR="$1"
  if [[ ! -f "$GAME_DIR/HouseParty.exe" ]]; then
    echo "ERROR: $GAME_DIR/HouseParty.exe not found." >&2
    exit 1
  fi
fi

if [[ "$MODE" == "lazy" ]]; then
  echo "=== Building House Party Android (Clean-Room Lazy JIT, 0 lifted symbols) ==="
  sh "$ROOT/tools/build_android_so.sh" --lazy
  (cd "$ROOT/android" && ./gradlew assembleRelease -PHP_LAZY_JIT=true --no-daemon)
  RAW="$ROOT/android/app/build/outputs/apk/release/app-release.apk"
  [[ -f "$RAW" ]] || RAW="$ROOT/android/app/build/outputs/apk/release/app-release-unsigned.apk"
  mkdir -p "$ROOT/out"
  cp -f "$RAW" "$ROOT/out/HouseParty-Android-lazy.apk"
  echo "Built: $ROOT/out/HouseParty-Android-lazy.apk"
else
  echo "=== Building House Party Android (Self-Build Expert AOT) ==="
  mkdir -p "$ROOT/ref"
  ln -sfn "$GAME_DIR" "$ROOT/ref/base"
  python3 "$ROOT/tools/rebase.py"
  for m in HouseParty UnityPlayer GameAssembly baselib lib_burst_generated libzipw; do
    sh "$ROOT/tools/lift_module.sh" "$m"
  done
  sh "$ROOT/tools/build_android_so.sh" --aot
  (cd "$ROOT/android" && ./gradlew assembleRelease -PHP_LAZY_JIT=false --no-daemon)
  RAW="$ROOT/android/app/build/outputs/apk/release/app-release.apk"
  [[ -f "$RAW" ]] || RAW="$ROOT/android/app/build/outputs/apk/release/app-release-unsigned.apk"
  mkdir -p "$ROOT/out"
  cp -f "$RAW" "$ROOT/out/HouseParty-Android-aot.apk"
  echo "Built: $ROOT/out/HouseParty-Android-aot.apk"
fi
