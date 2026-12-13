/*
 * modules_lazy.c - Clean-room PE64 module layout table for House Party Lazy JIT builds.
 * Contains zero lifted functions or game code; all modules are loaded from the player's own
 * House Party installation at runtime and compiled on-device by the Cranelift JIT.
 */
#ifdef W64_LAZY_JIT
#include "w64_gen.h"

static const uint32_t k_zero_disp = 0;

const w64_modspec_t w64_modspecs[] = {
    { "HouseParty",          "HouseParty.exe",                                          0x140000000ull, NULL, &k_zero_disp, NULL, 0 },
    { "UnityPlayer",         "UnityPlayer.dll",                                         0x180000000ull, NULL, &k_zero_disp, NULL, 0 },
    { "GameAssembly",        "GameAssembly.dll",                                        0x181F00000ull, NULL, &k_zero_disp, NULL, 0 },
    { "baselib",             "baselib.dll",                                             0x186300000ull, NULL, &k_zero_disp, NULL, 0 },
    { "lib_burst_generated", "HouseParty_Data/Plugins/x86_64/lib_burst_generated.dll",  0x186400000ull, NULL, &k_zero_disp, NULL, 0 },
    { "libzipw",             "HouseParty_Data/Plugins/x86_64/libzipw.dll",              0x186600000ull, NULL, &k_zero_disp, NULL, 0 },
};

const int w64_nmodspecs = (int)(sizeof(w64_modspecs) / sizeof(w64_modspecs[0]));
#endif /* W64_LAZY_JIT */
