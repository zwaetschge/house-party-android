# libmain.so: Dual-mode Win64 runtime + Direct3D 11 (DXVK Native) + either:
#   - Clean-Room Lazy JIT (-DHP_LAZY_JIT=ON, default): links Rust Cranelift JIT (libhpjit.a),
#     0 lifted game functions/symbols in the APK.
#   - Expert Self-Build AOT (-DHP_LAZY_JIT=OFF): compiles the six lifted PE64 modules from gen/.
# Results go to app/src/main/jniLibs/arm64-v8a and are never committed.
cmake_minimum_required(VERSION 3.22)
project(hprecomp C CXX)
add_link_options("-Wl,-z,max-page-size=16384")
set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
option(HP_LAZY_JIT "Build clean-room Lazy-JIT edition (0 lifted symbols)" ON)
set(GEN_DIR "${ROOT}/gen" CACHE PATH "generated code (AOT mode): <GEN_DIR>/<Module>/recomp_*.c")
set(GUEST_OPT "-O2;-march=armv8-a;-moutline-atomics" CACHE STRING "optimisation for generated code (ARMv8.0-A baseline)")
set(DXVK_SOURCE "${ROOT}/build/dxvk-src" CACHE PATH "DXVK prepared by gfx/dxvk/prepare.py + shaders.py")
set(HP_JIT_LIB "${ROOT}/jit/target/aarch64-linux-android/release/libhpjit.a" CACHE FILEPATH "Rust Cranelift JIT static library")

# SDL3 (shared: SDLActivity loads libSDL3.so itself)
set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory(${ROOT}/third_party/SDL3-3.2.12 sdl3)

# DXVK native 1.9.2b (d3d11 + dxgi), Android WSI
add_subdirectory(${ROOT}/gfx/dxvk dxvk)

# Optional libadrenotools (BSD-2-Clause) for on-demand DD-Turnip-Emu & custom Vulkan drivers
set(HP_HAVE_ADRENOTOOLS OFF)
if(EXISTS ${ROOT}/third_party/libadrenotools/CMakeLists.txt)
  add_subdirectory(${ROOT}/third_party/libadrenotools adrenotools)
  set(HP_HAVE_ADRENOTOOLS ON)
endif()

set(GUEST_OBJS)
set(EXTRA_RT_SRCS)
if(HP_LAZY_JIT)
  message(STATUS "House Party Android: Clean-Room Lazy JIT mode (0 lifted symbols)")
  if(NOT EXISTS "${HP_JIT_LIB}")
    message(FATAL_ERROR "Missing ${HP_JIT_LIB}; build jit/ with cargo build --release --target aarch64-linux-android --lib first")
  endif()
else()
  message(STATUS "House Party Android: Self-Build Expert AOT mode")
  set(MODULES HouseParty UnityPlayer GameAssembly baselib lib_burst_generated libzipw)
  file(STRINGS ${ROOT}/config/o0_host.txt O0_UNITS REGEX "^[A-Za-z]")
  foreach(M ${MODULES})
    file(GLOB SRC CONFIGURE_DEPENDS ${GEN_DIR}/${M}/recomp_*.c)
    add_library(g_${M} OBJECT ${SRC})
    target_include_directories(g_${M} PRIVATE ${ROOT}/runtime/include ${GEN_DIR}/${M})
    target_compile_definitions(g_${M} PRIVATE recomp_dispatch_table=${M}_dispatch_table
        recomp_dispatch_count=${M}_dispatch_count recomp_imports=${M}_imports)
    target_compile_options(g_${M} PRIVATE ${GUEST_OPT} -w -fwrapv -fno-strict-aliasing -ffp-contract=off -g0
        -fvisibility=hidden -fno-unwind-tables -fno-asynchronous-unwind-tables)
    set_property(TARGET g_${M} PROPERTY POSITION_INDEPENDENT_CODE ON)
    list(APPEND GUEST_OBJS $<TARGET_OBJECTS:g_${M}>)
  endforeach()
  foreach(u ${O0_UNITS})
    string(STRIP "${u}" u)
    set_source_files_properties(${GEN_DIR}/${u}.c PROPERTIES COMPILE_OPTIONS "-O0")
  endforeach()
  list(APPEND EXTRA_RT_SRCS ${GEN_DIR}/modules_table.c)
endif()

file(GLOB RT_SOURCES CONFIGURE_DEPENDS ${ROOT}/runtime/src/*.c)
add_library(main SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/android_main.c
    ${CMAKE_CURRENT_SOURCE_DIR}/vk_driver.cpp
    ${RT_SOURCES}
    ${ROOT}/runtime/include/eh64.c
    ${EXTRA_RT_SRCS}
    ${ROOT}/gfx/hp_d3d11.cpp
    ${GUEST_OBJS})
target_include_directories(main PRIVATE ${ROOT}/runtime/include ${ROOT}/runtime/src)
# ARMv8.0-A baseline + -moutline-atomics for broad arm64-v8a compatibility (Adreno 6xx/7xx/8xx, Mali, Xclipse)
# -fsigned-char: plain char is unsigned on arm64 but signed on the x86 host the runtime was developed on.
target_compile_options(main PRIVATE
    $<$<COMPILE_LANGUAGE:C>:-O2 -march=armv8-a -moutline-atomics -g -fwrapv -fno-strict-aliasing -ffp-contract=off -fsigned-char -Wno-unused-function>
    $<$<COMPILE_LANGUAGE:CXX>:-O2 -march=armv8-a -moutline-atomics -std=c++17 -w>)
if(HP_LAZY_JIT)
  target_compile_definitions(main PRIVATE W64_LAZY_JIT=1)
  target_link_libraries(main PRIVATE "${HP_JIT_LIB}")
endif()
if(HP_HAVE_ADRENOTOOLS)
  target_compile_definitions(main PRIVATE HP_ADRENOTOOLS=1)
  target_link_libraries(main PRIVATE adrenotools)
  target_link_options(main PRIVATE "-Wl,--exclude-libs,libadrenotools.a:liblinkernsbypass.a")
endif()
target_link_libraries(main PRIVATE SDL3::SDL3-shared hp_dxvk vulkan log android m dl)

# Native libvpx for House Party's VP8 TV videos (tools/build_libvpx.sh; runtime/src/vp8native.c)
set(VPX_DIR ${ROOT}/build/libvpx-android)
if(EXISTS ${VPX_DIR}/libvpx.a)
  target_include_directories(main PRIVATE ${VPX_DIR}/include)
  target_compile_definitions(main PRIVATE HP_NATIVE_VPX=1)
  target_link_libraries(main PRIVATE ${VPX_DIR}/libvpx.a)
else()
  message(WARNING "build/libvpx-android/libvpx.a missing: the game's VP8 decoder stays JIT/lifted. Run tools/build_libvpx.sh")
endif()

target_link_options(main PRIVATE "-Wl,-z,max-page-size=16384")
set_target_properties(main PROPERTIES LINKER_LANGUAGE CXX)
