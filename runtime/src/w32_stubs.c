/*
 * w32_stubs.c - user32, gdi32, imm32, shell32, ole32, oleaut32, advapi32,
 * setupapi, version.
 *
 * Nearly all of these imports belong to SDL's Win32 backend, which never runs
 * (SDL is replaced at the dynapi table). What the game itself calls gets a
 * real answer below; everything else logs its name once and returns 0.
 */
#include "w64.h"
#include <pthread.h>

const char *w64_current_hostfn(void);

static void quiet0(CPU *c)
{
    static const char *seen[512];
    static int n;
    static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
    const char *nm = w64_current_hostfn();
    int dup = 0;
    pthread_mutex_lock(&mu);
    for (int i = 0; i < n; i++) if (seen[i] == nm) { dup = 1; break; }
    if (!dup && n < 512) seen[n++] = nm;
    pthread_mutex_unlock(&mu);
    if (!dup) w64_log("[w32] %s -> 0 (stub)", nm);
    RET(0);
}

static void MessageBoxA_(CPU *c)
{
    w64_log("[msgbox] %s: %s", A(2) ? AS(2) : "", A(1) ? AS(1) : "");
    RET(1);   /* IDOK */
}
static void GetSystemMetrics_(CPU *c)
{
    int i = AI(0);
    RET(i == 0 ? 1920 : i == 1 ? 1080 : i == 80 ? 1 : 0);   /* SM_CXSCREEN, SM_CYSCREEN, SM_CMONITORS */
}
static void SHGetFolderPathW_(CPU *c)
{
    int csidl = AI(1) & 0xFF;
    const char *p = csidl == 0x1a ? "C:\\Users\\Player\\AppData\\Roaming" :
                    csidl == 0x1c ? "C:\\Users\\Player\\AppData\\Local" :
                    csidl == 0x05 ? "C:\\Users\\Player\\Documents" :
                    csidl == 0x28 ? "C:\\Users\\Player" : "C:\\Users\\Player\\AppData\\Roaming";
    utf8_to_w16(p, (uint16_t *)AP(4), 260);
    w64_log("[w32] SHGetFolderPathW(%#x) -> %s", csidl, p);
    RET(0);
}
static void ShellExecuteA_(CPU *c) { w64_log("[w32] ShellExecuteA %s %s (ignored)", A(1) ? AS(1) : "", A(2) ? AS(2) : ""); RET(42); }
static void ShellExecuteW_(CPU *c)
{
    char *a = A(1) ? w16_to_utf8(AW(1), -1) : strdup(""), *b = A(2) ? w16_to_utf8(AW(2), -1) : strdup("");
    w64_log("[w32] ShellExecuteW %s %s (ignored)", a, b);
    free(a); free(b);
    RET(42);
}
static void CommandLineToArgvW_(CPU *c)
{
    /* single argument: the executable */
    uint64_t *v = calloc(4, 8);
    uint16_t *s = utf8_to_w16_dup("C:\\Game\\HouseParty.exe");
    v[0] = (uint64_t)(uintptr_t)s;
    if (A(1)) wr32(A(1), 1);
    RET((uintptr_t)v);
}
static void CoInitializeEx_(CPU *c) { RET(0); }
static void CoCreateInstance_(CPU *c) { if (A(4)) wr64(A(4), 0); w64_log("[w32] CoCreateInstance (refused)"); RET(0x80040154u); /* REGDB_E_CLASSNOTREG */ }
static void GetFileVersionInfoSizeA_(CPU *c) { RET(0); }

static const w64_export_t named[] = {
    { "USER32.dll", "MessageBoxA", MessageBoxA_ },
    { "USER32.dll", "GetSystemMetrics", GetSystemMetrics_ },
    { "SHELL32.dll", "SHGetFolderPathW", SHGetFolderPathW_ },
    { "SHELL32.dll", "ShellExecuteA", ShellExecuteA_ },
    { "SHELL32.dll", "ShellExecuteW", ShellExecuteW_ },
    { "SHELL32.dll", "CommandLineToArgvW", CommandLineToArgvW_ },
    { "ole32.dll", "CoInitializeEx", CoInitializeEx_ },
    { "ole32.dll", "OleInitialize", CoInitializeEx_ },
    { "ole32.dll", "CoCreateInstance", CoCreateInstance_ },
    { "VERSION.dll", "GetFileVersionInfoSizeA", GetFileVersionInfoSizeA_ },
    { 0 }
};

__attribute__((constructor)) static void w32_stubs_init(void) { w64_register(named); }
