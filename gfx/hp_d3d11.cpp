// hp_d3d11.cpp - Direct3D 11 + DXGI for the recompiled 64-bit guest, backed by DXVK native.
//
// No wrapper objects: the guest is identity-mapped and receives DXVK's own interface pointers
// (runtime/src/native_call.c forwards its vtable calls). This file creates the device and the
// factory, and knows the handful of methods the generic forwarding cannot call:
//   - float arguments / results (ClearDepthStencilView, Set/GetResourceMinLOD),
//   - DXGI descriptions with WCHAR names (DXVK native: 4-byte wchar_t, Windows: 2 bytes).
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <d3d11_4.h>
#include <dxgi1_6.h>

extern "C" {
void w64_log(const char* fmt, ...);
void* hp_wsi_host_open(uint32_t w, uint32_t h);
void* hp_wsi_window_handle(void);
void hp_wsi_present_begin(void);
void hp_wsi_present_end(void);
void w64_sem_release(uint64_t h);
}

extern "C" HRESULT WINAPI D3D11CreateDevice(IDXGIAdapter*, D3D_DRIVER_TYPE, HMODULE, UINT,
    const D3D_FEATURE_LEVEL*, UINT, UINT, ID3D11Device**, D3D_FEATURE_LEVEL*, ID3D11DeviceContext**);
extern "C" HRESULT WINAPI CreateDXGIFactory1(REFIID, void**);

namespace {
enum { NK_GENERIC = 1, NK_CLEAR_DSV, NK_SET_MINLOD, NK_GET_MINLOD, NK_PRESENT, NK_PRESENT1, NK_DESC_FIRST = 16 };
enum { D_ADAPTER, D_ADAPTER1, D_ADAPTER2, D_ADAPTER3, D_OUTPUT, D_OUTPUT1 };

// vtable index of a virtual method from its pointer-to-member (Itanium C++ ABI; AArch64 uses the
// ARM variant with the virtual flag in the adjustment).
template <class T, class M> int vidx(M T::*pm) {
    struct { uintptr_t ptr; intptr_t adj; } r;
    static_assert(sizeof(pm) == sizeof(r), "pointer to member layout");
    std::memcpy(&r, &pm, sizeof r);
#if defined(__aarch64__) || defined(__arm__)
    return (r.adj & 1) ? int(r.ptr / sizeof(void*)) : -1;
#else
    return (r.ptr & 1) ? int((r.ptr - 1) / sizeof(void*)) : -1;
#endif
}

struct Slot { int idx, kind; };

// Is `self` (exactly) an object of interface T, and fn its method at one of the slots?
template <class T> int probe(void* self, uint64_t fn, const Slot* slots, int n) {
    IUnknown* u = static_cast<IUnknown*>(self);
    void** vt0 = *reinterpret_cast<void***>(self);
    int cand = 0;       // only ask the object (QueryInterface) when fn sits in one of the slots
    for (int i = 0; i < n; i++)
        if (slots[i].idx >= 0 && reinterpret_cast<uint64_t>(vt0[slots[i].idx]) == fn) cand = 1;
    if (!cand) return 0;
    void* p = nullptr;
    if (FAILED(u->QueryInterface(__uuidof(T), &p)) || !p) return 0;
    bool same = p == self;
    static_cast<IUnknown*>(p)->Release();
    if (!same) return 0;
    void** vt = *reinterpret_cast<void***>(self);
    for (int i = 0; i < n; i++)
        if (slots[i].idx >= 0 && reinterpret_cast<uint64_t>(vt[slots[i].idx]) == fn) return slots[i].kind;
    return 0;
}

bool g_logged_slots = false;
}  // namespace

extern "C" int hp_native_classify(void* self, uint64_t fn) {
    static const Slot ctx[] = {
        { vidx(&ID3D11DeviceContext::ClearDepthStencilView), NK_CLEAR_DSV },
        { vidx(&ID3D11DeviceContext::SetResourceMinLOD), NK_SET_MINLOD },
        { vidx(&ID3D11DeviceContext::GetResourceMinLOD), NK_GET_MINLOD },
    };
    static const Slot adapter[] = {
        { vidx(&IDXGIAdapter::GetDesc), NK_DESC_FIRST + D_ADAPTER },
        { vidx(&IDXGIAdapter1::GetDesc1), NK_DESC_FIRST + D_ADAPTER1 },
        { vidx(&IDXGIAdapter2::GetDesc2), NK_DESC_FIRST + D_ADAPTER2 },
        { vidx(&IDXGIAdapter4::GetDesc3), NK_DESC_FIRST + D_ADAPTER3 },
    };
    static const Slot output[] = {
        { vidx(&IDXGIOutput::GetDesc), NK_DESC_FIRST + D_OUTPUT },
        { vidx(&IDXGIOutput6::GetDesc1), NK_DESC_FIRST + D_OUTPUT1 },
    };
    static const Slot swap[] = {
        { vidx(&IDXGISwapChain::Present), NK_PRESENT },
        { vidx(&IDXGISwapChain1::Present1), NK_PRESENT1 },
    };
    if (!g_logged_slots) {
        g_logged_slots = true;
        w64_log("[d3d11] vtable slots: ClearDSV %d MinLOD %d/%d, adapter desc %d/%d/%d/%d, output desc %d/%d",
                ctx[0].idx, ctx[1].idx, ctx[2].idx, adapter[0].idx, adapter[1].idx, adapter[2].idx, adapter[3].idx,
                output[0].idx, output[1].idx);
    }
    int k;
    if ((k = probe<ID3D11DeviceContext>(self, fn, ctx, 3))) return k;
    if ((k = probe<IDXGIAdapter4>(self, fn, adapter, 4))) return k;
    if ((k = probe<IDXGIAdapter1>(self, fn, adapter, 2))) return k;
    if ((k = probe<IDXGIOutput6>(self, fn, output, 2))) return k;
    if ((k = probe<IDXGIOutput>(self, fn, output, 1))) return k;
    if ((k = probe<IDXGISwapChain1>(self, fn, swap, 2))) return k;
    if ((k = probe<IDXGISwapChain>(self, fn, swap, 1))) return k;
    return NK_GENERIC;
}

// GetDesc*(this, out): call with a native-layout struct, convert the name to UTF-16.
extern "C" int32_t hp_native_desc_call(int kind, void* self, uint64_t fn, void* out) {
    alignas(16) uint8_t buf[2048];
    std::memset(buf, 0, sizeof buf);
    using F = HRESULT (*)(void*, void*);
    HRESULT hr = reinterpret_cast<F>(fn)(self, out ? buf : nullptr);
    if (FAILED(hr) || !out) return hr;
    size_t nchars = 0, nsize = 0;
    switch (kind - NK_DESC_FIRST) {
    case D_ADAPTER:  nchars = 128; nsize = sizeof(DXGI_ADAPTER_DESC); break;
    case D_ADAPTER1: nchars = 128; nsize = sizeof(DXGI_ADAPTER_DESC1); break;
    case D_ADAPTER2: nchars = 128; nsize = sizeof(DXGI_ADAPTER_DESC2); break;
    case D_ADAPTER3: nchars = 128; nsize = sizeof(DXGI_ADAPTER_DESC3); break;
    case D_OUTPUT:   nchars = 32;  nsize = sizeof(DXGI_OUTPUT_DESC); break;
    case D_OUTPUT1:  nchars = 32;  nsize = sizeof(DXGI_OUTPUT_DESC1); break;
    default: return hr;
    }
    const WCHAR* name = reinterpret_cast<const WCHAR*>(buf);
    uint16_t* g = static_cast<uint16_t*>(out);
    for (size_t i = 0; i < nchars; i++) g[i] = uint16_t(name[i]);
    std::memcpy(static_cast<uint8_t*>(out) + nchars * 2, buf + nchars * sizeof(WCHAR), nsize - nchars * sizeof(WCHAR));
    return hr;
}

extern "C" int32_t hp_d3d11_create_device(void* adapter, uint32_t driver, uint32_t flags, const void* levels,
                                          uint32_t nlevels, uint32_t sdk, void** device, void* level, void** context) {
#ifndef __ANDROID__
    // host test: present into an X window (Xvfb), sized like the runtime's screen
    if (!hp_wsi_window_handle()) {
        uint32_t w = 1280, h = 720;
        if (const char* s = getenv("W64_SCREEN")) std::sscanf(s, "%ux%u", &w, &h);
        hp_wsi_host_open(w, h);
    }
#endif
    flags &= ~uint32_t(D3D11_CREATE_DEVICE_DEBUG);
    HRESULT hr = D3D11CreateDevice(static_cast<IDXGIAdapter*>(adapter), D3D_DRIVER_TYPE(driver), nullptr, flags,
                                   static_cast<const D3D_FEATURE_LEVEL*>(levels), nlevels, sdk,
                                   reinterpret_cast<ID3D11Device**>(device), static_cast<D3D_FEATURE_LEVEL*>(level),
                                   reinterpret_cast<ID3D11DeviceContext**>(context));
    unsigned fl = 0;
    if (device && *device) fl = static_cast<ID3D11Device*>(*device)->GetFeatureLevel();
    w64_log("[d3d11] D3D11CreateDevice(adapter %p, driver %u, flags %#x, %u levels) -> %#x, feature level %#x",
            adapter, driver, flags, nlevels, unsigned(hr), fl);
    return hr;
}

extern "C" int32_t hp_dxgi_create_factory(uint32_t flags, const void* riid, void** out) {
    HRESULT hr = CreateDXGIFactory1(*static_cast<const IID*>(riid), out);
    w64_log("[dxgi] CreateDXGIFactory(flags %#x) -> %#x %p", flags, unsigned(hr), out ? *out : nullptr);
    return hr;
}

// IDXGISwapChain::Present / IDXGISwapChain1::Present1. Waits while the app has no surface
// (paused), and keeps the frame latency waitable object counting when DXVK skips a present
// (DXGI_STATUS_OCCLUDED, no swap chain): on Windows it is signalled for every Present, and Unity
// waits on it before each frame.
extern "C" int32_t hp_native_present(int kind, void* self, uint64_t fn, uint32_t sync, uint32_t flags, const void* params) {
    hp_wsi_present_begin();
    HRESULT hr;
    if (kind == NK_PRESENT1)
        hr = reinterpret_cast<HRESULT (*)(void*, UINT, UINT, const void*)>(fn)(self, sync, flags, params);
    else
        hr = reinterpret_cast<HRESULT (*)(void*, UINT, UINT)>(fn)(self, sync, flags);
    hp_wsi_present_end();
    static unsigned long n, bad;
    n++;
    if (hr != S_OK && !(flags & DXGI_PRESENT_TEST)) {
        if (bad++ < 20) w64_log("[dxgi] Present #%lu (sync %u flags %#x) -> %#x", n, sync, flags, unsigned(hr));
        IDXGISwapChain2* sc2 = nullptr;
        if (SUCCEEDED(static_cast<IUnknown*>(self)->QueryInterface(__uuidof(IDXGISwapChain2), reinterpret_cast<void**>(&sc2))) && sc2) {
            HANDLE h = sc2->GetFrameLatencyWaitableObject();
            if (h) w64_sem_release(reinterpret_cast<uint64_t>(h));
            sc2->Release();
        }
    }
    if (n == 1 || n == 100 || n == 1000) w64_log("[dxgi] %lu presents", n);
    return hr;
}
