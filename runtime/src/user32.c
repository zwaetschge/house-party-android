/*
 * user32.c - windows, messages, monitors, keyboard/mouse state and the small things around them
 * for Unity's Windows player.
 *
 * One process-wide message queue (Unity pumps messages on its main thread). Window procedures are
 * guest code and are called with w64_call. The screen is W64_SCREEN=<w>x<h> (default 1920x1080);
 * the Android front end sets it to the real surface size. Input from the host (SDL on Linux,
 * touch on Android) arrives through w64_user32_post_input() as ordinary window messages.
 */
#define _GNU_SOURCE
#include "w64.h"
#include <pthread.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

uint32_t w64_wait_objs(int n, const uint64_t *hs, int all, uint32_t ms);

/* ------------------------------------------------------------------ screen */
static int g_sw = 1920, g_sh = 1080, g_hz = 60;
static void screen_init(void)
{
    static int done;
    if (done) return;
    done = 1;
    const char *s = getenv("W64_SCREEN");
    if (s) sscanf(s, "%dx%d", &g_sw, &g_sh);
}
void w64_user32_set_screen(int w, int h) { screen_init(); g_sw = w; g_sh = h; }

/* ------------------------------------------------------------------ classes + windows */
typedef struct { uint16_t atom; char name[128]; uint64_t wndproc; int extra; } wclass_t;
typedef struct {
    int used; uint64_t hwnd; wclass_t *cls; uint64_t wndproc, user, id, parent;
    uint32_t style, exstyle; int x, y, w, h, visible, shown_once;
    uint8_t extra[256];
} wnd_t;
static wclass_t g_cls[64]; static int g_ncls;
static wnd_t g_wnd[64];
static pthread_mutex_t g_wmu2 = PTHREAD_MUTEX_INITIALIZER;
#define HWND_BASE 0x10010ull
#define HMONITOR_1 0x10001ull
#define HDC_FAKE 0x5DCull
static uint64_t g_focus, g_capture;

static wnd_t *wnd(uint64_t h)
{
    if (h < HWND_BASE || (h - HWND_BASE) % 16) return NULL;
    uint64_t i = (h - HWND_BASE) / 16;
    return i < 64 && g_wnd[i].used ? &g_wnd[i] : NULL;
}
uint64_t w64_user32_main_window(void) { for (int i = 0; i < 64; i++) if (g_wnd[i].used && !g_wnd[i].parent) return g_wnd[i].hwnd; return 0; }

static wclass_t *class_find(uint64_t name, int wide)
{
    if (name < 0x10000) { for (int i = 0; i < g_ncls; i++) if (g_cls[i].atom == name) return &g_cls[i]; return NULL; }
    char *n = wide ? w16_to_utf8((const uint16_t *)(uintptr_t)name, -1) : strdup((const char *)(uintptr_t)name);
    wclass_t *r = NULL;
    for (int i = 0; i < g_ncls; i++) if (!strcasecmp(g_cls[i].name, n)) { r = &g_cls[i]; break; }
    free(n);
    return r;
}
static uint16_t class_add(uint64_t name, int wide, uint64_t proc, int extra)
{
    wclass_t *c = class_find(name, wide);
    if (!c && g_ncls < 64) c = &g_cls[g_ncls++];
    if (!c) return 0;
    if (name >= 0x10000) {
        char *n = wide ? w16_to_utf8((const uint16_t *)(uintptr_t)name, -1) : strdup((const char *)(uintptr_t)name);
        snprintf(c->name, sizeof c->name, "%s", n);
        free(n);
    }
    c->atom = (uint16_t)(0xC000 + (c - g_cls));
    c->wndproc = proc; c->extra = extra;
    return c->atom;
}
/* WNDCLASSEXW: cbSize 0, style 4, lpfnWndProc 8, cbClsExtra 16, cbWndExtra 20, hInstance 24,
 * hIcon 32, hCursor 40, hbrBackground 48, lpszMenuName 56, lpszClassName 64, hIconSm 72 */
static void RegisterClassExW_(CPU *c) { uint64_t w = A(0); RET(class_add(rd64(w + 64), 1, rd64(w + 8), (int)rd32(w + 20))); }
/* WNDCLASSW: style 0, lpfnWndProc 8, cbClsExtra 16, cbWndExtra 20, hInstance 24, hIcon 32, hCursor 40,
 * hbrBackground 48, lpszMenuName 56, lpszClassName 64 */
static void RegisterClassW_(CPU *c) { uint64_t w = A(0); RET(class_add(rd64(w + 64), 1, rd64(w + 8), (int)rd32(w + 20))); }
static void UnregisterClassW_(CPU *c) { RET(1); }

static uint64_t call_proc(CPU *c, wnd_t *w, uint32_t msg, uint64_t wp, uint64_t lp)
{
    if (!w || !w->wndproc) return 0;
    return w64_call(c, w->wndproc, 4, w->hwnd, (uint64_t)msg, wp, lp);
}
static void send_size(CPU *c, wnd_t *w)
{
    call_proc(c, w, 0x0005 /* WM_SIZE */, 0, ((uint64_t)(uint16_t)w->h << 16) | (uint16_t)w->w);
}

/* CreateWindowExW(exstyle, class, name, style, x, y, w, h, parent, menu, inst, param) */
static void CreateWindowExW_(CPU *c)
{
    screen_init();
    uint32_t exs = AU(0), style = AU(3);
    wclass_t *cls = class_find(A(1), 1);
    int x = AI(4), y = AI(5), w = AI(6), h = AI(7);
    uint64_t parent = w64_arg(c, 8), menu = w64_arg(c, 9), param = w64_arg(c, 11);
    pthread_mutex_lock(&g_wmu2);
    int i = 0; while (i < 64 && g_wnd[i].used) i++;
    if (i == 64) { pthread_mutex_unlock(&g_wmu2); RET(0); }
    wnd_t *wn = &g_wnd[i];
    memset(wn, 0, sizeof *wn);
    wn->used = 1; wn->hwnd = HWND_BASE + 16 * (uint64_t)i; wn->cls = cls;
    wn->wndproc = cls ? cls->wndproc : 0; wn->style = style; wn->exstyle = exs;
    wn->parent = parent; wn->id = menu;
    if (x == (int)0x80000000) x = 0;
    if (y == (int)0x80000000) y = 0;
    if (w == (int)0x80000000 || w <= 0) w = g_sw;
    if (h == (int)0x80000000 || h <= 0) h = g_sh;
    wn->x = x; wn->y = y; wn->w = w; wn->h = h;
    pthread_mutex_unlock(&g_wmu2);
    char *cn = A(1) >= 0x10000 ? w16_to_utf8(AW(1), -1) : strdup("#atom");
    w64_log("[user32] CreateWindowExW %s %dx%d style %#x -> %#llx", cn, w, h, style, (unsigned long long)wn->hwnd);
    free(cn);
    /* CREATESTRUCTW: lpCreateParams 0, hInstance 8, hMenu 16, hwndParent 24, cy 32, cx 36, y 40, x 44,
     * style 48, lpszName 56, lpszClass 64, dwExStyle 72 */
    uint8_t *cs = calloc(1, 80);
    memcpy(cs, &param, 8); memcpy(cs + 16, &menu, 8); memcpy(cs + 24, &parent, 8);
    memcpy(cs + 32, &h, 4); memcpy(cs + 36, &w, 4); memcpy(cs + 40, &y, 4); memcpy(cs + 44, &x, 4);
    memcpy(cs + 48, &style, 4); { uint64_t q = A(2); memcpy(cs + 56, &q, 8); q = A(1); memcpy(cs + 64, &q, 8); }
    memcpy(cs + 72, &exs, 4);
    uint64_t hwnd = wn->hwnd;
    call_proc(c, wn, 0x0081 /* WM_NCCREATE */, 0, (uint64_t)(uintptr_t)cs);
    call_proc(c, wn, 0x0001 /* WM_CREATE */, 0, (uint64_t)(uintptr_t)cs);
    free(cs);
    if (style & 0x10000000 /* WS_VISIBLE */) { wn->visible = 1; send_size(c, wn); }
    RET(hwnd);
}
static void DestroyWindow_(CPU *c)
{
    wnd_t *w = wnd(A(0));
    if (!w) RET(0);
    call_proc(c, w, 0x0002 /* WM_DESTROY */, 0, 0);
    call_proc(c, w, 0x0082 /* WM_NCDESTROY */, 0, 0);
    w->used = 0;
    RET(1);
}
static void DefWindowProcW_(CPU *c)
{
    uint32_t msg = AU(1);
    switch (msg) {
    case 0x0081: RET(1);                                  /* WM_NCCREATE */
    case 0x0010: { wnd_t *w = wnd(A(0)); if (w) call_proc(c, w, 0x0002, 0, 0); RET(0); }   /* WM_CLOSE -> WM_DESTROY */
    case 0x0084: RET(1);                                  /* WM_NCHITTEST: HTCLIENT */
    }
    RET(0);
}
static void ShowWindow_(CPU *c)
{
    wnd_t *w = wnd(A(0));
    if (!w) RET(0);
    int was = w->visible, cmd = AI(1);
    w->visible = cmd != 0;
    if (w->visible && !w->shown_once) {
        w->shown_once = 1;
        call_proc(c, w, 0x0018 /* WM_SHOWWINDOW */, 1, 0);
        send_size(c, w);
        call_proc(c, w, 0x001C /* WM_ACTIVATEAPP */, 1, 0);
        call_proc(c, w, 0x0006 /* WM_ACTIVATE */, 1 /* WA_ACTIVE */, 0);
        g_focus = w->hwnd;
        call_proc(c, w, 0x0007 /* WM_SETFOCUS */, 0, 0);
    }
    RET(was);
}
static void UpdateWindow_(CPU *c) { RET(wnd(A(0)) != NULL); }
static void set_pos(CPU *c, wnd_t *w, int x, int y, int cx, int cy, int move, int size)
{
    if (move) { w->x = x; w->y = y; }
    if (size && (cx != w->w || cy != w->h)) { w->w = cx; w->h = cy; send_size(c, w); }
}
/* SetWindowPos(hwnd, after, x, y, cx, cy, flags): SWP_NOSIZE 1, SWP_NOMOVE 2, SWP_SHOWWINDOW 0x40, SWP_HIDEWINDOW 0x80 */
static void SetWindowPos_(CPU *c)
{
    wnd_t *w = wnd(A(0));
    if (!w) RET(0);
    uint32_t fl = (uint32_t)w64_arg(c, 6);
    set_pos(c, w, AI(2), AI(3), (int)w64_arg(c, 4), (int)w64_arg(c, 5), !(fl & 2), !(fl & 1));
    if (fl & 0x40) w->visible = 1;
    if (fl & 0x80) w->visible = 0;
    RET(1);
}
static void MoveWindow_(CPU *c)
{
    wnd_t *w = wnd(A(0));
    if (!w) RET(0);
    set_pos(c, w, AI(1), AI(2), AI(3), (int)w64_arg(c, 4), 1, 1);
    RET(1);
}
static void put_rect(uint64_t r, int l, int t, int rr, int b) { int32_t v[4] = { l, t, rr, b }; memcpy((void *)(uintptr_t)r, v, 16); }
static void GetClientRect_(CPU *c) { wnd_t *w = wnd(A(0)); if (!w) { screen_init(); put_rect(A(1), 0, 0, g_sw, g_sh); RET(1); } put_rect(A(1), 0, 0, w->w, w->h); RET(1); }
static void GetWindowRect_(CPU *c)
{
    screen_init();
    wnd_t *w = wnd(A(0));
    if (!w) { put_rect(A(1), 0, 0, g_sw, g_sh); RET(1); }
    put_rect(A(1), w->x, w->y, w->x + w->w, w->y + w->h);
    RET(1);
}
static void AdjustWindowRectEx_(CPU *c) { RET(1); }       /* no borders: client == window */
static void ClientToScreen_(CPU *c) { wnd_t *w = wnd(A(0)); if (w) { int32_t *p = AP(1); p[0] += w->x; p[1] += w->y; } RET(1); }
static void ScreenToClient_(CPU *c) { wnd_t *w = wnd(A(0)); if (w) { int32_t *p = AP(1); p[0] -= w->x; p[1] -= w->y; } RET(1); }
/* WINDOWPLACEMENT: length, flags, showCmd, ptMinPosition, ptMaxPosition, rcNormalPosition */
static void GetWindowPlacement_(CPU *c)
{
    wnd_t *w = wnd(A(0));
    uint8_t *p = AP(1);
    memset(p + 4, 0, 40);
    uint32_t show = 1; memcpy(p + 8, &show, 4);
    if (w) put_rect(A(1) + 28, w->x, w->y, w->x + w->w, w->y + w->h);
    RET(1);
}
static uint64_t long_get(wnd_t *w, int idx)
{
    switch (idx) {
    case -4: return w->wndproc;                           /* GWLP_WNDPROC */
    case -6: return 0x180000000ull;                       /* GWLP_HINSTANCE */
    case -8: return w->parent;                            /* GWLP_HWNDPARENT */
    case -12: return w->id;                               /* GWLP_ID */
    case -16: return w->style;
    case -20: return w->exstyle;
    case -21: return w->user;                             /* GWLP_USERDATA */
    }
    if (idx >= 0 && idx + 8 <= 256) { uint64_t v; memcpy(&v, w->extra + idx, 8); return v; }
    return 0;
}
static uint64_t long_set(wnd_t *w, int idx, uint64_t v, int sz)
{
    uint64_t old = long_get(w, idx);
    switch (idx) {
    case -4: w->wndproc = v; break;
    case -8: w->parent = v; break;
    case -12: w->id = v; break;
    case -16: w->style = (uint32_t)v; break;
    case -20: w->exstyle = (uint32_t)v; break;
    case -21: w->user = v; break;
    default: if (idx >= 0 && idx + sz <= 256) memcpy(w->extra + idx, &v, (size_t)sz);
    }
    return old;
}
static void GetWindowLongPtrW_(CPU *c) { wnd_t *w = wnd(A(0)); RET(w ? long_get(w, AI(1)) : 0); }
static void GetWindowLongA_(CPU *c) { wnd_t *w = wnd(A(0)); RET(w ? (uint32_t)long_get(w, AI(1)) : 0); }
static void SetWindowLongPtrW_(CPU *c) { wnd_t *w = wnd(A(0)); RET(w ? long_set(w, AI(1), A(2), 8) : 0); }
static void SetWindowLongA_(CPU *c) { wnd_t *w = wnd(A(0)); RET(w ? (uint32_t)long_set(w, AI(1), AU(2), 4) : 0); }
static void IsWindowVisible_(CPU *c) { wnd_t *w = wnd(A(0)); RET(w && w->visible); }
static void IsIconic_(CPU *c) { RET(0); }
static void GetParent_(CPU *c) { wnd_t *w = wnd(A(0)); RET(w ? w->parent : 0); }
static void GetDesktopWindow_(CPU *c) { RET(0x10000ull); }
static void GetFocus_(CPU *c) { RET(g_focus); }
static void SetFocus_(CPU *c) { uint64_t old = g_focus; if (wnd(A(0))) g_focus = A(0); RET(old); }
static void GetActiveWindow_(CPU *c) { RET(g_focus ? g_focus : w64_user32_main_window()); }
static void GetForegroundWindow_(CPU *c) { RET(g_focus ? g_focus : w64_user32_main_window()); }
static void SetForegroundWindow_(CPU *c) { RET(1); }
static void SetCapture_(CPU *c) { uint64_t o = g_capture; g_capture = A(0); RET(o); }
static void ReleaseCapture_(CPU *c) { g_capture = 0; RET(1); }
static void EnumWindows_(CPU *c)
{
    uint64_t proc = A(0), lp = A(1);
    for (int i = 0; i < 64; i++)
        if (g_wnd[i].used && !g_wnd[i].parent)
            if (!(uint32_t)w64_call(c, proc, 2, g_wnd[i].hwnd, lp)) break;
    RET(1);
}

/* ------------------------------------------------------------------ messages */
typedef struct { uint64_t hwnd; uint32_t msg; uint64_t wp, lp; uint32_t time; } qmsg_t;
static qmsg_t g_q[1024]; static int g_qh, g_qn;
static pthread_mutex_t g_qmu = PTHREAD_MUTEX_INITIALIZER;
static int g_quit = -1;
typedef struct { uint64_t hwnd, id, proc; uint32_t ms; uint64_t next_ns; int used; } wtimer_t;
static wtimer_t g_timers[32];

static uint32_t now_ms(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (uint32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000); }
static void q_post(uint64_t hwnd, uint32_t msg, uint64_t wp, uint64_t lp)
{
    pthread_mutex_lock(&g_qmu);
    if (g_qn < 1024) { g_q[(g_qh + g_qn) % 1024] = (qmsg_t){ hwnd, msg, wp, lp, now_ms() }; g_qn++; }
    pthread_mutex_unlock(&g_qmu);
}
/* Host input (SDL / Android touch) -> messages for the main window. */
void w64_user32_post_input(uint32_t msg, uint64_t wp, uint64_t lp)
{
    uint64_t h = g_focus ? g_focus : w64_user32_main_window();
    if (h) q_post(h, msg, wp, lp);
}
void (*w64_user32_pump)(void);                            /* set by the host front end */

static int q_take(qmsg_t *m, uint64_t hwnd, uint32_t lo, uint32_t hi, int remove)
{
    if (w64_user32_pump) w64_user32_pump();
    uint64_t now = w64_now_ns();
    for (int i = 0; i < 32; i++)
        if (g_timers[i].used && now >= g_timers[i].next_ns) {
            g_timers[i].next_ns = now + (uint64_t)g_timers[i].ms * 1000000ull;
            q_post(g_timers[i].hwnd, 0x0113 /* WM_TIMER */, g_timers[i].id, g_timers[i].proc);
        }
    pthread_mutex_lock(&g_qmu);
    for (int k = 0; k < g_qn; k++) {
        qmsg_t *q = &g_q[(g_qh + k) % 1024];
        if (hwnd && hwnd != (uint64_t)-1 && q->hwnd != hwnd) continue;
        if ((lo || hi) && (q->msg < lo || q->msg > hi)) continue;
        *m = *q;
        if (remove) {
            for (int j = k; j > 0; j--) g_q[(g_qh + j) % 1024] = g_q[(g_qh + j - 1) % 1024];
            g_qh = (g_qh + 1) % 1024; g_qn--;
        }
        pthread_mutex_unlock(&g_qmu);
        return 1;
    }
    pthread_mutex_unlock(&g_qmu);
    if (g_quit >= 0) { *m = (qmsg_t){ 0, 0x0012 /* WM_QUIT */, (uint64_t)g_quit, 0, now_ms() }; if (remove) g_quit = -1; return 1; }
    return 0;
}
/* MSG: hwnd 0, message 8, wParam 16, lParam 24, time 32, pt 36 */
static void put_msg(uint64_t p, const qmsg_t *m)
{
    memset((void *)(uintptr_t)p, 0, 48);
    wr64(p, m->hwnd); wr32(p + 8, m->msg); wr64(p + 16, m->wp); wr64(p + 24, m->lp); wr32(p + 32, m->time);
}
static void PeekMessageW_(CPU *c)
{
    qmsg_t m;
    if (!q_take(&m, A(1), AU(2), AU(3), (int)(w64_arg(c, 4) & 1))) RET(0);
    put_msg(A(0), &m);
    RET(1);
}
static void GetMessageW_(CPU *c)
{
    qmsg_t m;
    while (!q_take(&m, A(1), AU(2), AU(3), 1)) usleep(2000);
    put_msg(A(0), &m);
    RET(m.msg != 0x0012);
}
static void TranslateMessage_(CPU *c) { RET(0); }
static void DispatchMessageW_(CPU *c)
{
    uint64_t p = A(0);
    uint64_t hwnd = rd64(p), wp = rd64(p + 16), lp = rd64(p + 24);
    uint32_t msg = rd32(p + 8);
    if (msg == 0x0113 && lp) RET(w64_call(c, lp, 4, hwnd, (uint64_t)msg, wp, (uint64_t)now_ms()));   /* TIMERPROC */
    RET(call_proc(c, wnd(hwnd), msg, wp, lp));
}
static void SendMessageW_(CPU *c) { RET(call_proc(c, wnd(A(0)), AU(1), A(2), A(3))); }
static void SendMessageTimeoutA_(CPU *c) { uint64_t r = call_proc(c, wnd(A(0)), AU(1), A(2), A(3)); if (w64_arg(c, 6)) wr64(w64_arg(c, 6), r); RET(1); }
static void PostMessageW_(CPU *c) { q_post(A(0), AU(1), A(2), A(3)); RET(1); }
static void PostQuitMessage_(CPU *c) { g_quit = AI(0); RETV(); }
static void MsgWaitForMultipleObjects_(CPU *c)       /* (n, handles, waitAll, ms, wakeMask) */
{
    uint32_t n = AU(0), ms = AU(3);
    uint64_t hs[64];
    for (uint32_t i = 0; i < n && i < 64; i++) hs[i] = rd64(A(1) + 8 * i);
    uint64_t t0 = w64_now_ns();
    for (;;) {
        pthread_mutex_lock(&g_qmu); int have = g_qn > 0 || g_quit >= 0; pthread_mutex_unlock(&g_qmu);
        if (have) RET(n);                                 /* WAIT_OBJECT_0 + n: input available */
        if (n) { uint32_t r = w64_wait_objs((int)n, hs, AI(2), 2); if (r != 258) RET(r); }
        else usleep(2000);
        if (ms != 0xFFFFFFFFu && w64_now_ns() - t0 >= (uint64_t)ms * 1000000ull) RET(258);   /* WAIT_TIMEOUT */
        if (w64_user32_pump) w64_user32_pump();
    }
}
static void SetTimer_(CPU *c)
{
    for (int i = 0; i < 32; i++)
        if (!g_timers[i].used || (g_timers[i].hwnd == A(0) && g_timers[i].id == A(1))) {
            g_timers[i] = (wtimer_t){ A(0), A(1) ? A(1) : (uint64_t)(i + 1), A(3), AU(2), w64_now_ns() + (uint64_t)AU(2) * 1000000ull, 1 };
            RET(g_timers[i].id);
        }
    RET(0);
}
static void KillTimer_(CPU *c) { for (int i = 0; i < 32; i++) if (g_timers[i].used && g_timers[i].hwnd == A(0) && g_timers[i].id == A(1)) g_timers[i].used = 0; RET(1); }
static void GetMessageExtraInfo_(CPU *c) { RET(0); }
static uint32_t g_nextmsg = 0xC100;
static void RegisterWindowMessage_(CPU *c) { RET(__atomic_fetch_add(&g_nextmsg, 1, __ATOMIC_RELAXED)); }

/* ------------------------------------------------------------------ monitors / display modes */
static void MonitorFrom_(CPU *c) { RET(HMONITOR_1); }
/* MONITORINFO(EX)W: cbSize 0, rcMonitor 4, rcWork 20, dwFlags 36, szDevice[32] 40 (EX) */
static void get_monitor_info(CPU *c, int wide)
{
    screen_init();
    uint64_t mi = A(1);
    uint32_t cb = rd32(mi);
    put_rect(mi + 4, 0, 0, g_sw, g_sh);
    put_rect(mi + 20, 0, 0, g_sw, g_sh);
    wr32(mi + 36, 1);                                     /* MONITORINFOF_PRIMARY */
    if (cb >= 72) {
        if (wide) utf8_to_w16("\\\\.\\DISPLAY1", (uint16_t *)(uintptr_t)(mi + 40), 32);
        else strcpy((char *)(uintptr_t)(mi + 40), "\\\\.\\DISPLAY1");
    }
    RET(1);
}
static void GetMonitorInfoW_(CPU *c) { get_monitor_info(c, 1); }
static void GetMonitorInfoA_(CPU *c) { get_monitor_info(c, 0); }
static void EnumDisplayMonitors_(CPU *c)
{
    screen_init();
    int32_t *r = calloc(1, 16); r[2] = g_sw; r[3] = g_sh;
    w64_call(c, A(2), 4, HMONITOR_1, HDC_FAKE, (uint64_t)(uintptr_t)r, A(3));
    free(r);
    RET(1);
}
/* DEVMODEW: dmSize 68, dmFields 72, dmBitsPerPel 168, dmPelsWidth 172, dmPelsHeight 176, dmDisplayFrequency 184 (220 bytes)
 * DEVMODEA: dmSize 36, dmFields 40, dmBitsPerPel 104, dmPelsWidth 108, dmPelsHeight 112, dmDisplayFrequency 120 (156 bytes) */
static void fill_devmode(uint64_t d, int wide)
{
    screen_init();
    uint32_t size = wide ? 220 : 156, osz = wide ? 68 : 36, ofl = wide ? 72 : 40, obpp = wide ? 168 : 104;
    memset((void *)(uintptr_t)d, 0, size);
    if (wide) utf8_to_w16("\\\\.\\DISPLAY1", (uint16_t *)(uintptr_t)d, 32); else strcpy((char *)(uintptr_t)d, "\\\\.\\DISPLAY1");
    wr16(d + osz, (uint16_t)size);
    wr32(d + ofl, 0x40000 | 0x80000 | 0x100000 | 0x400000);   /* BITSPERPEL | PELSWIDTH | PELSHEIGHT | DISPLAYFREQUENCY */
    wr32(d + obpp, 32);
    wr32(d + obpp + 4, (uint32_t)g_sw);
    wr32(d + obpp + 8, (uint32_t)g_sh);
    wr32(d + obpp + 16, (uint32_t)g_hz);
}
/* EnumDisplaySettings(name, mode, DEVMODE*): one mode - the screen (ENUM_CURRENT/REGISTRY_SETTINGS = -1/-2) */
static void EnumDisplaySettingsW_(CPU *c) { int m = AI(1); if (m > 0) RET(0); fill_devmode(A(2), 1); RET(1); }
static void EnumDisplaySettingsA_(CPU *c) { int m = AI(1); if (m > 0) RET(0); fill_devmode(A(2), 0); RET(1); }
/* DISPLAY_DEVICEA: cb 0, DeviceName[32] 4, DeviceString[128] 36, StateFlags 164, DeviceID[128] 168, DeviceKey[128] 296 */
static void EnumDisplayDevicesA_(CPU *c)
{
    if (AU(1) > 0) RET(0);
    uint64_t d = A(2);
    memset((void *)(uintptr_t)(d + 4), 0, 420);
    strcpy((char *)(uintptr_t)(d + 4), A(0) ? "\\\\.\\DISPLAY1\\Monitor0" : "\\\\.\\DISPLAY1");
    strcpy((char *)(uintptr_t)(d + 36), A(0) ? "Generic Monitor" : "Android GPU");
    wr32(d + 164, 1 | 4);                                 /* ATTACHED_TO_DESKTOP | PRIMARY_DEVICE */
    RET(1);
}
static void DisplayConfigFail_(CPU *c) { RET(50); }      /* ERROR_NOT_SUPPORTED: Unity falls back to EnumDisplaySettings */
static void GetSystemMetrics_(CPU *c)
{
    screen_init();
    switch (AI(0)) {
    case 0: case 16: case 78: RET((uint32_t)g_sw);        /* SM_CXSCREEN, SM_CXFULLSCREEN, SM_CXVIRTUALSCREEN */
    case 1: case 17: case 79: RET((uint32_t)g_sh);
    case 80: RET(1);                                      /* SM_CMONITORS */
    case 43: RET(3);                                      /* SM_CMOUSEBUTTONS */
    case 19: RET(1);                                      /* SM_MOUSEPRESENT */
    case 32: case 33: RET(8);                             /* SM_CXSIZEFRAME */
    case 4: RET(23);                                      /* SM_CYCAPTION */
    }
    RET(0);
}
static void SystemParametersInfoW_(CPU *c)
{
    screen_init();
    if (AU(0) == 0x30 && A(2)) put_rect(A(2), 0, 0, g_sw, g_sh);   /* SPI_GETWORKAREA */
    RET(1);
}

/* ------------------------------------------------------------------ keyboard / mouse state */
static uint8_t g_keys[256];
static int g_mx, g_my;
void w64_user32_key_state(int vk, int down) { if (vk >= 0 && vk < 256) g_keys[vk] = down ? 0x80 : 0; }
void w64_user32_mouse_pos(int x, int y) { g_mx = x; g_my = y; }
static void GetKeyState_(CPU *c) { int vk = AI(0) & 0xFF; RET((uint16_t)(g_keys[vk] ? 0xFF80 : 0)); }
static void GetAsyncKeyState_(CPU *c) { int vk = AI(0) & 0xFF; RET((uint16_t)(g_keys[vk] ? 0x8000 : 0)); }
static void GetCursorPos_(CPU *c) { int32_t *p = AP(0); p[0] = g_mx; p[1] = g_my; RET(1); }
static void SetCursorPos_(CPU *c) { g_mx = AI(0); g_my = AI(1); RET(1); }
static void ClipCursor_(CPU *c) { RET(1); }
static void SetCursor_(CPU *c) { RET(0); }
static void ShowCursor_(CPU *c) { static int n; n += AI(0) ? 1 : -1; RET((uint32_t)n); }
static void TrackMouseEvent_(CPU *c) { RET(1); }
static void GetKeyboardLayout_(CPU *c) { RET(0x04090409ull); }
static void GetKeyboardLayoutNameW_(CPU *c) { utf8_to_w16("00000409", (uint16_t *)AP(0), 9); RET(1); }
static void MapVirtualKeyW_(CPU *c) { RET(0); }
static void ToUnicode_(CPU *c) { RET(0); }
static void GetKeyNameTextW_(CPU *c) { if (A(1) && AI(2) > 0) ((uint16_t *)AP(1))[0] = 0; RET(0); }
static void RegisterRawInputDevices_(CPU *c) { RET(1); }
static void GetRawInputData_(CPU *c) { RET(0xFFFFFFFFu); }
static void GetRawInputBuffer_(CPU *c) { if (A(1)) wr32(A(1), 0); RET(0); }
static void GetRawInputDeviceList_(CPU *c) { if (A(1)) wr32(A(1), 0); RET(0); }
static void GetRawInputDeviceInfoW_(CPU *c) { RET(0xFFFFFFFFu); }

/* ------------------------------------------------------------------ the rest */
static void ret1(CPU *c) { RET(1); }
static void ret0(CPU *c) { RET(0); }
static void GetDC_(CPU *c) { RET(HDC_FAKE); }
static void LoadIconOrCursor_(CPU *c) { RET(0x7F00ull + (A(1) & 0xFF)); }
static void GetDoubleClickTime_(CPU *c) { RET(500); }
static void GetCaretBlinkTime_(CPU *c) { RET(530); }
static void GetThreadDesktop_(CPU *c) { RET(0x10002ull); }
static void RegisterDeviceNotificationW_(CPU *c) { RET(0xDE71CEull); }
static void DialogBoxParamW_(CPU *c) { w64_log("[user32] DialogBoxParamW (no dialogs) -> IDOK"); RET(1); }
static void CopyRect_(CPU *c) { if (!A(0) || !A(1)) RET(0); memcpy(AP(0), AP(1), 16); RET(1); }
static void OffsetRect_(CPU *c) { int32_t *r = AP(0); r[0] += AI(1); r[2] += AI(1); r[1] += AI(2); r[3] += AI(2); RET(1); }
static void PtInRect_(CPU *c) { int32_t *r = AP(0); int32_t x = (int32_t)A(1), y = (int32_t)(A(1) >> 32); RET(x >= r[0] && x < r[2] && y >= r[1] && y < r[3]); }

static const w64_export_t user32_exports[] = {
    { "USER32.dll", "RegisterClassExW", RegisterClassExW_ }, { "USER32.dll", "RegisterClassW", RegisterClassW_ },
    { "USER32.dll", "UnregisterClassW", UnregisterClassW_ },
    { "USER32.dll", "CreateWindowExW", CreateWindowExW_ }, { "USER32.dll", "DestroyWindow", DestroyWindow_ },
    { "USER32.dll", "DefWindowProcW", DefWindowProcW_ }, { "USER32.dll", "ShowWindow", ShowWindow_ },
    { "USER32.dll", "UpdateWindow", UpdateWindow_ }, { "USER32.dll", "SetWindowPos", SetWindowPos_ },
    { "USER32.dll", "MoveWindow", MoveWindow_ }, { "USER32.dll", "GetClientRect", GetClientRect_ },
    { "USER32.dll", "GetWindowRect", GetWindowRect_ }, { "USER32.dll", "AdjustWindowRectEx", AdjustWindowRectEx_ },
    { "USER32.dll", "ClientToScreen", ClientToScreen_ }, { "USER32.dll", "ScreenToClient", ScreenToClient_ },
    { "USER32.dll", "GetWindowPlacement", GetWindowPlacement_ },
    { "USER32.dll", "GetWindowLongPtrW", GetWindowLongPtrW_ }, { "USER32.dll", "GetWindowLongA", GetWindowLongA_ },
    { "USER32.dll", "SetWindowLongPtrW", SetWindowLongPtrW_ }, { "USER32.dll", "SetWindowLongPtrA", SetWindowLongPtrW_ },
    { "USER32.dll", "SetWindowLongA", SetWindowLongA_ },
    { "USER32.dll", "IsWindowVisible", IsWindowVisible_ }, { "USER32.dll", "IsIconic", IsIconic_ },
    { "USER32.dll", "GetParent", GetParent_ }, { "USER32.dll", "GetDesktopWindow", GetDesktopWindow_ },
    { "USER32.dll", "GetFocus", GetFocus_ }, { "USER32.dll", "SetFocus", SetFocus_ },
    { "USER32.dll", "GetActiveWindow", GetActiveWindow_ }, { "USER32.dll", "GetForegroundWindow", GetForegroundWindow_ },
    { "USER32.dll", "SetForegroundWindow", SetForegroundWindow_ }, { "USER32.dll", "AllowSetForegroundWindow", ret1 },
    { "USER32.dll", "SetCapture", SetCapture_ }, { "USER32.dll", "ReleaseCapture", ReleaseCapture_ },
    { "USER32.dll", "EnumWindows", EnumWindows_ },
    { "USER32.dll", "PeekMessageW", PeekMessageW_ }, { "USER32.dll", "PeekMessageA", PeekMessageW_ },
    { "USER32.dll", "GetMessageW", GetMessageW_ }, { "USER32.dll", "TranslateMessage", TranslateMessage_ },
    { "USER32.dll", "DispatchMessageW", DispatchMessageW_ }, { "USER32.dll", "SendMessageW", SendMessageW_ },
    { "USER32.dll", "SendMessageTimeoutA", SendMessageTimeoutA_ }, { "USER32.dll", "PostMessageW", PostMessageW_ },
    { "USER32.dll", "PostQuitMessage", PostQuitMessage_ }, { "USER32.dll", "MsgWaitForMultipleObjects", MsgWaitForMultipleObjects_ },
    { "USER32.dll", "SetTimer", SetTimer_ }, { "USER32.dll", "KillTimer", KillTimer_ },
    { "USER32.dll", "GetMessageExtraInfo", GetMessageExtraInfo_ },
    { "USER32.dll", "RegisterWindowMessageA", RegisterWindowMessage_ }, { "USER32.dll", "RegisterWindowMessageW", RegisterWindowMessage_ },
    { "USER32.dll", "MonitorFromWindow", MonitorFrom_ }, { "USER32.dll", "MonitorFromPoint", MonitorFrom_ },
    { "USER32.dll", "MonitorFromRect", MonitorFrom_ },
    { "USER32.dll", "GetMonitorInfoW", GetMonitorInfoW_ }, { "USER32.dll", "GetMonitorInfoA", GetMonitorInfoA_ },
    { "USER32.dll", "EnumDisplayMonitors", EnumDisplayMonitors_ },
    { "USER32.dll", "EnumDisplaySettingsW", EnumDisplaySettingsW_ }, { "USER32.dll", "EnumDisplaySettingsA", EnumDisplaySettingsA_ },
    { "USER32.dll", "EnumDisplayDevicesA", EnumDisplayDevicesA_ },
    { "USER32.dll", "GetDisplayConfigBufferSizes", DisplayConfigFail_ }, { "USER32.dll", "QueryDisplayConfig", DisplayConfigFail_ },
    { "USER32.dll", "DisplayConfigGetDeviceInfo", DisplayConfigFail_ },
    { "USER32.dll", "GetSystemMetrics", GetSystemMetrics_ }, { "USER32.dll", "SystemParametersInfoW", SystemParametersInfoW_ },
    { "USER32.dll", "GetKeyState", GetKeyState_ }, { "USER32.dll", "GetAsyncKeyState", GetAsyncKeyState_ },
    { "USER32.dll", "GetCursorPos", GetCursorPos_ }, { "USER32.dll", "SetCursorPos", SetCursorPos_ },
    { "USER32.dll", "ClipCursor", ClipCursor_ }, { "USER32.dll", "SetCursor", SetCursor_ },
    { "USER32.dll", "ShowCursor", ShowCursor_ }, { "USER32.dll", "TrackMouseEvent", TrackMouseEvent_ },
    { "USER32.dll", "DestroyCursor", ret1 }, { "USER32.dll", "DestroyIcon", ret1 },
    { "USER32.dll", "LoadCursorA", LoadIconOrCursor_ }, { "USER32.dll", "LoadIconA", LoadIconOrCursor_ },
    { "USER32.dll", "LoadIconW", LoadIconOrCursor_ }, { "USER32.dll", "LoadImageW", LoadIconOrCursor_ },
    { "USER32.dll", "GetKeyboardLayout", GetKeyboardLayout_ }, { "USER32.dll", "GetKeyboardLayoutNameW", GetKeyboardLayoutNameW_ },
    { "USER32.dll", "MapVirtualKeyW", MapVirtualKeyW_ }, { "USER32.dll", "MapVirtualKeyA", MapVirtualKeyW_ },
    { "USER32.dll", "MapVirtualKeyExA", MapVirtualKeyW_ }, { "USER32.dll", "ToUnicode", ToUnicode_ },
    { "USER32.dll", "GetKeyNameTextW", GetKeyNameTextW_ },
    { "USER32.dll", "RegisterRawInputDevices", RegisterRawInputDevices_ }, { "USER32.dll", "GetRawInputData", GetRawInputData_ },
    { "USER32.dll", "GetRawInputBuffer", GetRawInputBuffer_ }, { "USER32.dll", "GetRawInputDeviceList", GetRawInputDeviceList_ },
    { "USER32.dll", "GetRawInputDeviceInfoW", GetRawInputDeviceInfoW_ },
    { "USER32.dll", "GetDC", GetDC_ }, { "USER32.dll", "ReleaseDC", ret1 }, { "USER32.dll", "ValidateRect", ret1 },
    { "USER32.dll", "SetWindowTextW", ret1 }, { "USER32.dll", "GetDoubleClickTime", GetDoubleClickTime_ },
    { "USER32.dll", "GetCaretBlinkTime", GetCaretBlinkTime_ }, { "USER32.dll", "DragDetect", ret0 },
    { "USER32.dll", "GetThreadDesktop", GetThreadDesktop_ }, { "USER32.dll", "GetUserObjectInformationA", ret0 },
    { "USER32.dll", "RegisterDeviceNotificationW", RegisterDeviceNotificationW_ }, { "USER32.dll", "UnregisterDeviceNotification", ret1 },
    { "USER32.dll", "DialogBoxParamW", DialogBoxParamW_ }, { "USER32.dll", "EndDialog", ret1 },
    { "USER32.dll", "SendDlgItemMessageW", ret0 }, { "USER32.dll", "SetDlgItemTextA", ret1 }, { "USER32.dll", "SetDlgItemTextW", ret1 },
    { "USER32.dll", "OpenClipboard", ret0 }, { "USER32.dll", "CloseClipboard", ret1 }, { "USER32.dll", "EmptyClipboard", ret0 },
    { "USER32.dll", "GetClipboardData", ret0 }, { "USER32.dll", "SetClipboardData", ret0 }, { "USER32.dll", "IsClipboardFormatAvailable", ret0 },
    { "USER32.dll", "CopyRect", CopyRect_ }, { "USER32.dll", "OffsetRect", OffsetRect_ }, { "USER32.dll", "PtInRect", PtInRect_ },
    { "dwmapi.dll", "DwmGetWindowAttribute", ret0 }, { "dwmapi.dll", "DwmSetWindowAttribute", ret0 },
    { 0 }
};
__attribute__((constructor(102))) static void user32_init(void) { w64_register(user32_exports); }
