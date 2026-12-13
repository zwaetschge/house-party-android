#!/bin/sh
# Build libmain.so + libSDL3.so for arm64-v8a with the NDK and drop them into jniLibs.
#   tools/build_android_so.sh --lazy [ninja-target...]   (Clean-Room Lazy JIT, 0 lifted symbols)
#   tools/build_android_so.sh --aot  [ninja-target...]   (Self-Build Expert AOT from gen/)
# env: ANDROID_SDK (default /sdk), GUEST_OPT (default "-O2;-march=armv8-a;-moutline-atomics"), JOBS (default 14)
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SDK=${ANDROID_SDK:-/sdk}
NDK=$SDK/ndk/27.3.13750724
CMAKE=$SDK/cmake/3.31.6/bin/cmake

MODE=lazy
if [ "$1" = "--aot" ]; then MODE=aot; shift
elif [ "$1" = "--lazy" ]; then MODE=lazy; shift
fi

# Re-prepare DXVK if prepare.py changed
git config --global --add safe.directory '*' 2>/dev/null || true
SRC=$ROOT/build/dxvk-src
if [ ! -f "$SRC/PREPARE_SHA256" ] || [ "$(cat "$SRC/PREPARE_SHA256")" != "$(sha256sum "$ROOT/gfx/dxvk/prepare.py" | cut -d' ' -f1)" ]; then
  python3 "$ROOT/gfx/dxvk/prepare.py" "$ROOT/third_party/dxvk-native" "$SRC"
  python3 "$ROOT/gfx/dxvk/shaders.py" "$SRC"
fi

[ -f "$ROOT/build/libvpx-android/libvpx.a" ] || sh "$ROOT/tools/build_libvpx.sh"

if [ "$MODE" = "lazy" ]; then
  BD=$ROOT/build/android-lazy
  JIT_LIB=$ROOT/jit/target/aarch64-linux-android/release/libhpjit.a
  if [ ! -f "$JIT_LIB" ]; then
    echo "Building Rust Cranelift JIT (libhpjit.a)..."
    (cd "$ROOT/jit" && \
      CARGO_TARGET_AARCH64_LINUX_ANDROID_LINKER="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android29-clang" \
      CC_aarch64_linux_android="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android29-clang" \
      AR_aarch64_linux_android="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-ar" \
      cargo build --release --target aarch64-linux-android --lib)
  fi
  EXTRA_CMAKE="-DHP_LAZY_JIT=ON -DHP_JIT_LIB=$JIT_LIB"
else
  BD=$ROOT/build/android-aot
  python3 "$ROOT/tools/gen_modules.py" "$ROOT/ref/lift/layout.json" "$ROOT/gen/modules_table.c"
  EXTRA_CMAKE="-DHP_LAZY_JIT=OFF -DGUEST_OPT=${GUEST_OPT:--O2;-march=armv8-a;-moutline-atomics}"
fi

mkdir -p "$BD"
$CMAKE -S "$ROOT/android/native" -B "$BD" -G Ninja -DCMAKE_MAKE_PROGRAM="$SDK/cmake/3.31.6/bin/ninja" \
  -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 \
  -DANDROID_STL=c++_static -DCMAKE_BUILD_TYPE=Release $EXTRA_CMAKE > "$BD.cmake.log" 2>&1 || { tail -40 "$BD.cmake.log"; exit 1; }

if [ $# -gt 0 ]; then
  "$SDK/cmake/3.31.6/bin/ninja" -C "$BD" -j"${JOBS:-14}" "$@"
  exit $?
fi
"$SDK/cmake/3.31.6/bin/ninja" -C "$BD" -j"${JOBS:-14}"

J=$ROOT/android/app/src/main/jniLibs/arm64-v8a
rm -rf "$J"
mkdir -p "$J"
S=$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip
"$S" --strip-debug -o "$J/libmain.so" "$BD/libmain.so"
"$S" --strip-unneeded -o "$J/libSDL3.so" "$(find "$BD" -name libSDL3.so | head -1)"
for hk in libhook_impl.so libmain_hook.so libfile_redirect_hook.so libgsl_alloc_hook.so; do
  P=$(find "$BD/adrenotools" -name "$hk" 2>/dev/null | head -1)
  [ -n "$P" ] && "$S" --strip-unneeded -o "$J/$hk" "$P"
done
ls -lh "$J"
