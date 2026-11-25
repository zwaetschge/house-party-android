/*
 * vuplex.c - VuplexWebViewWindows.dll without a browser.
 *
 * House Party ships Vuplex 3D WebView (Chromium/CEF, 200+ MB of native code) for in-game web
 * pages. The port has no browser: the DLL "loads", every function does nothing (WebView_new gives
 * NULL, setters report success), so the game's initialisation goes on instead of stopping at a
 * DllNotFoundException ("Initializing game" never finished). WebView_getRenderFunction hands
 * out a render callback that does nothing.
 */
#include "w64.h"

#define VUPLEX "VuplexWebViewWindows.dll"
/* most functions are setters whose bool result means "applied" (false makes the C# side throw
 * "Chromium is already running"): report success */
static void nothing(CPU *c) { RET(1); }
static void none(CPU *c)
{
    static int logged;
    if (!logged) { logged = 1; w64_log("[vuplex] web view requested - not available in this port"); }
    RET(0);
}
static void render_noop(CPU *c) { RETV(); }
static void getRenderFunction(CPU *c) { RET(w64_hostfn_named(VUPLEX, "hp_render_noop")); }

static const w64_export_t vuplex_exports[] = {
    { VUPLEX, "hp_render_noop", render_noop }, { VUPLEX, "WebView_getRenderFunction", getRenderFunction },
    { VUPLEX, "UnityPluginLoad", nothing },
    { VUPLEX, "WebView_browserProcessIsRunning", none },
    { VUPLEX, "WebView_canGoBack", none },
    { VUPLEX, "WebView_canGoForward", none },
    { VUPLEX, "WebView_cancelAuth", nothing },
    { VUPLEX, "WebView_cancelFileSelection", nothing },
    { VUPLEX, "WebView_cancelImeComposition", nothing },
    { VUPLEX, "WebView_click", nothing },
    { VUPLEX, "WebView_continueAuth", nothing },
    { VUPLEX, "WebView_continueFileSelection", nothing },
    { VUPLEX, "WebView_copy", nothing },
    { VUPLEX, "WebView_createPdf", nothing },
    { VUPLEX, "WebView_cut", nothing },
    { VUPLEX, "WebView_deleteCookies", nothing },
    { VUPLEX, "WebView_depositPointer", nothing },
    { VUPLEX, "WebView_destroy", nothing },
    { VUPLEX, "WebView_destroyTexture", nothing },
    { VUPLEX, "WebView_enableRemoteDebugging", nothing },
    { VUPLEX, "WebView_executeJavaScript", nothing },
    { VUPLEX, "WebView_finishImeComposition", nothing },
    { VUPLEX, "WebView_getCookies", nothing },
    { VUPLEX, "WebView_globallySetUserAgent", nothing },
    { VUPLEX, "WebView_globallySetUserAgentToMobile", nothing },
    { VUPLEX, "WebView_goBack", nothing },
    { VUPLEX, "WebView_goForward", nothing },
    { VUPLEX, "WebView_initializePlugin", nothing },
    { VUPLEX, "WebView_keyDown", nothing },
    { VUPLEX, "WebView_keyUp", nothing },
    { VUPLEX, "WebView_loadHtml", nothing },
    { VUPLEX, "WebView_loadUrl", nothing },
    { VUPLEX, "WebView_loadUrlWithHeaders", nothing },
    { VUPLEX, "WebView_movePointer", nothing },
    { VUPLEX, "WebView_new", none },
    { VUPLEX, "WebView_paste", nothing },
    { VUPLEX, "WebView_pointerDown", nothing },
    { VUPLEX, "WebView_pointerUp", nothing },
    { VUPLEX, "WebView_reload", nothing },
    { VUPLEX, "WebView_removePointer", nothing },
    { VUPLEX, "WebView_render", nothing },
    { VUPLEX, "WebView_resizeWithPixelDensity", nothing },
    { VUPLEX, "WebView_scroll", nothing },
    { VUPLEX, "WebView_scrollAtPoint", nothing },
    { VUPLEX, "WebView_selectAll", nothing },
    { VUPLEX, "WebView_selectClientCertificate", nothing },
    { VUPLEX, "WebView_sendDevToolsMessage", nothing },
    { VUPLEX, "WebView_sendKey", nothing },
    { VUPLEX, "WebView_sendTouchEvent", nothing },
    { VUPLEX, "WebView_setAcceleratedPaintEnabled", nothing },
    { VUPLEX, "WebView_setAudioMuted", nothing },
    { VUPLEX, "WebView_setAuthEnabled", nothing },
    { VUPLEX, "WebView_setAutoplayEnabled", nothing },
    { VUPLEX, "WebView_setCachePath", nothing },
    { VUPLEX, "WebView_setCameraAndMicrophoneEnabled", nothing },
    { VUPLEX, "WebView_setChromiumLogLevel", nothing },
    { VUPLEX, "WebView_setChromiumLogPath", nothing },
    { VUPLEX, "WebView_setClientCertificateSelectionEnabled", nothing },
    { VUPLEX, "WebView_setCommandLineArguments", nothing },
    { VUPLEX, "WebView_setConsoleMessageEventsEnabled", nothing },
    { VUPLEX, "WebView_setCookie", nothing },
    { VUPLEX, "WebView_setCursorTypeEventsEnabled", nothing },
    { VUPLEX, "WebView_setDefaultBackgroundEnabled", nothing },
    { VUPLEX, "WebView_setDownloadsEnabled", nothing },
    { VUPLEX, "WebView_setFileSelectionEnabled", nothing },
    { VUPLEX, "WebView_setFocused", nothing },
    { VUPLEX, "WebView_setFocusedInputFieldEventsEnabled", nothing },
    { VUPLEX, "WebView_setIgnoreCertificateErrors", nothing },
    { VUPLEX, "WebView_setImeComposition", nothing },
    { VUPLEX, "WebView_setNativeFileDialogEnabled", nothing },
    { VUPLEX, "WebView_setNativeJavaScriptDialogsEnabled", nothing },
    { VUPLEX, "WebView_setPopupMode", nothing },
    { VUPLEX, "WebView_setRenderingEnabled", nothing },
    { VUPLEX, "WebView_setScreenSharingEnabled", nothing },
    { VUPLEX, "WebView_setStorageEnabled", nothing },
    { VUPLEX, "WebView_setTargetFrameRate", nothing },
    { VUPLEX, "WebView_setUserAgent", nothing },
    { VUPLEX, "WebView_setUserAgentToMobile", nothing },
    { VUPLEX, "WebView_setZoomLevel", nothing },
    { VUPLEX, "WebView_stopLoad", nothing },
    { VUPLEX, "WebView_terminateBrowserProcess", nothing },
    { VUPLEX, "WebView_zoomIn", nothing },
    { VUPLEX, "WebView_zoomOut", nothing },
    { 0 }
};
__attribute__((constructor(102))) static void vuplex_init(void) { w64_register(vuplex_exports); }
