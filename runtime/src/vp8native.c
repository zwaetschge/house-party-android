/*
 * vp8native.c - the game's VP8 video decoder replaced by native libvpx (Android).
 *
 * UnityPlayer carries libvpx 1.3.0 (with Unity's changes) for VideoClips. Its SSE/MMX assembly,
 * lifted to C, needed a whole core for House Party's TV video, and the decode runs as a Unity job:
 * the main thread waited for it every frame (house ~20 fps, menu without video ~60). Unity reaches
 * the decoder only through the vpx_codec_iface_t function pointers (ctx->iface->init/decode/...,
 * indirect calls -> dispatch), so these entries are host functions here that drive a native
 * libvpx VP8 decoder (NEON, threads). Guest memory is identity-mapped: decoded planes are handed
 * to the game as they are.
 *
 * Guest layouts (Win64, this libvpx build):
 *   vpx_codec_ctx_t: name 0, iface 8, err 0x10, err_detail 0x18, init_flags 0x20, config.dec 0x28,
 *                    priv 0x30 (also the alg_priv the iface functions get)
 *   vpx_codec_dec_cfg_t: threads, w, h (3 x u32)
 *   vpx_image_t: fmt 0, w 4, h 8, bit_depth 0xc, d_w 0x10, d_h 0x14, x/y_chroma_shift 0x18/0x1c,
 *                planes[4] 0x20, stride[4] 0x40, bps 0x50, user_priv 0x58, img_data 0x60,
 *                img_data_owner 0x68, self_allocd 0x6c
 *   vpx_codec_stream_info_t: sz, w, h, is_kf (u32)
 * W64_VPX_LIFTED=1 keeps the lifted decoder (comparison).
 */
#include "w64.h"
#ifdef HP_NATIVE_VPX
#include <unistd.h>
#include <vpx/vpx_decoder.h>
#include <vpx/vp8dx.h>

void w64_add_override(uint64_t va, w64_fn fn, const char *name);   /* core.c */

/* UnityPlayer 1.5.2.14040: the VP8 decoder interface (vpx_codec_vp8_dx_algo) */
#define VA_INIT       0x181325060ull
#define VA_DESTROY    0x1813251c0ull
#define VA_GET_SI     0x181325320ull
#define VA_DECODE     0x181325340ull
#define VA_GET_FRAME  0x181325860ull
#define VA_CTRL_SETREF 0x181325a10ull
#define VA_CTRL_CPYREF 0x181325bd0ull
#define VA_CTRL_256   0x181325d40ull
#define VA_CTRL_257   0x181325e10ull
#define VA_CTRL_258   0x181325d80ull
#define VA_CTRL_259   0x181325e50ull

typedef struct {
    uint8_t guest[0x400];          /* ctx->priv as the game sees it (it writes a few fields) */
    vpx_codec_ctx_t dec;
    int ok;
    uint64_t user_priv;
    uint8_t img[0x80];             /* guest vpx_image_t */
} vpxn_t;

static void vpxn_init(CPU *c)                      /* (ctx, mr_cfg) */
{
    uint64_t ctx = A(0);
    if (rd64(ctx + 0x30)) RET(0);
    vpxn_t *n = calloc(1, sizeof *n);
    vpx_codec_dec_cfg_t cfg = { 0, 0, 0 };
    uint64_t cfgp = rd64(ctx + 0x28);
    if (cfgp) {
        cfg.w = rd32(cfgp + 4); cfg.h = rd32(cfgp + 8);
        memcpy(n->guest + 0xd8, (void *)(uintptr_t)cfgp, 12);
        wr64(ctx + 0x28, (uint64_t)(uintptr_t)(n->guest + 0xd8));
    }
    long cpus = sysconf(_SC_NPROCESSORS_ONLN);
    cfg.threads = cpus > 4 ? 4 : cpus > 1 ? (unsigned)cpus : 1;
    n->ok = vpx_codec_dec_init(&n->dec, vpx_codec_vp8_dx(), &cfg, 0) == VPX_CODEC_OK;
    uint32_t fl = rd32(ctx + 0x20);
    memcpy(n->guest + 8, &fl, 4);
    wr64(ctx + 0x30, (uint64_t)(uintptr_t)n);
    w64_log("[vpx] native VP8 decoder %s (%s, %u threads)", n->ok ? "ready" : "FAILED", vpx_codec_version_str(), cfg.threads);
    RET(n->ok ? VPX_CODEC_OK : VPX_CODEC_ERROR);
}

static void vpxn_destroy(CPU *c)                   /* (alg_priv) */
{
    vpxn_t *n = (vpxn_t *)AP(0);
    if (n) { if (n->ok) vpx_codec_destroy(&n->dec); free(n); }
    RET(VPX_CODEC_OK);
}

static void vpxn_decode(CPU *c)                    /* (alg_priv, data, size, user_priv, deadline) */
{
    vpxn_t *n = (vpxn_t *)AP(0);
    if (!n || !n->ok) RET(VPX_CODEC_ERROR);
    n->user_priv = A(3);
    vpx_codec_err_t r = vpx_codec_decode(&n->dec, (const uint8_t *)AP(1), AU(2), NULL, 0);
    static int bad;
    if (r != VPX_CODEC_OK && bad++ < 10) w64_log("[vpx] decode: %s", vpx_codec_error(&n->dec));
    RET((uint32_t)r);
}

static void vpxn_get_frame(CPU *c)                 /* (alg_priv, iter*) -> vpx_image_t* */
{
    vpxn_t *n = (vpxn_t *)AP(0);
    uint64_t iter = A(1);
    if (!n || !n->ok || !iter || rd64(iter)) RET(0);
    vpx_codec_iter_t it = NULL;
    vpx_image_t *im = vpx_codec_get_frame(&n->dec, &it);
    if (!im) RET(0);
    uint8_t *g = n->img;
    memset(g, 0, sizeof n->img);
    uint32_t u[8] = { 0x102 /* I420 */, im->w, im->h, 8, im->d_w, im->d_h, im->x_chroma_shift, im->y_chroma_shift };
    memcpy(g, u, sizeof u);
    for (int i = 0; i < 4; i++) {
        uint64_t p = (uint64_t)(uintptr_t)im->planes[i];
        int32_t s = im->stride[i];
        memcpy(g + 0x20 + 8 * i, &p, 8);
        memcpy(g + 0x40 + 4 * i, &s, 4);
    }
    int32_t bps = 12; memcpy(g + 0x50, &bps, 4);
    memcpy(g + 0x58, &n->user_priv, 8);
    uint64_t data = (uint64_t)(uintptr_t)im->img_data; memcpy(g + 0x60, &data, 8);
    wr64(iter, (uint64_t)(uintptr_t)g);
    RET((uint64_t)(uintptr_t)g);
}

static void vpxn_get_si(CPU *c)                    /* (alg_priv, si*) */
{
    vpxn_t *n = (vpxn_t *)AP(0);
    uint64_t si = A(1);
    if (!n || !n->ok || !si) RET(VPX_CODEC_INVALID_PARAM);
    vpx_codec_stream_info_t s = { sizeof s, 0, 0, 0 };
    vpx_codec_err_t r = vpx_codec_get_stream_info(&n->dec, &s);
    wr32(si + 4, s.w); wr32(si + 8, s.h); wr32(si + 12, s.is_kf);
    RET((uint32_t)r);
}

/* controls: (alg_priv, id, va_list) - the reference queries answer "none", the rest is ignored */
static void vpxn_ctrl_query(CPU *c) { uint64_t ap = A(2), p = ap ? rd64(ap) : 0; if (p) wr32(p, 0); RET(VPX_CODEC_OK); }
static void vpxn_ctrl_ok(CPU *c) { RET(VPX_CODEC_OK); }
static void vpxn_ctrl_no(CPU *c) { RET(VPX_CODEC_INCAPABLE); }

void hp_vp8_register_if_match(void)
{
    const char *e = getenv("W64_VPX_LIFTED");
    if (e && *e == '1') return;
    w64_module_t *up = w64_module_find("UnityPlayer");
    if (!up || up->base != 0x180000000ull || up->size != 0x01e65000ull) return;
    uint32_t pe = rd32(up->base + 0x3c);
    uint32_t ts = rd32(up->base + pe + 8);
    if (ts != 0x68d678afu) {
        w64_log("[vpx] UnityPlayer build timestamp %#x != 0x68d678af; skipping native VP8 override", ts);
        return;
    }
    w64_add_override(VA_INIT, vpxn_init, "vp8 init (native libvpx)");
    w64_add_override(VA_DESTROY, vpxn_destroy, "vp8 destroy");
    w64_add_override(VA_GET_SI, vpxn_get_si, "vp8 get_si");
    w64_add_override(VA_DECODE, vpxn_decode, "vp8 decode");
    w64_add_override(VA_GET_FRAME, vpxn_get_frame, "vp8 get_frame");
    w64_add_override(VA_CTRL_SETREF, vpxn_ctrl_no, "vp8 ctrl set_reference");
    w64_add_override(VA_CTRL_CPYREF, vpxn_ctrl_no, "vp8 ctrl copy_reference");
    w64_add_override(VA_CTRL_256, vpxn_ctrl_query, "vp8 ctrl last_ref_updates");
    w64_add_override(VA_CTRL_257, vpxn_ctrl_query, "vp8 ctrl frame_corrupted");
    w64_add_override(VA_CTRL_258, vpxn_ctrl_query, "vp8 ctrl last_ref_used");
    w64_add_override(VA_CTRL_259, vpxn_ctrl_ok, "vp8 ctrl 259");
}
#endif
