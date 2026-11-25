package ch.plum.houseparty;

import android.app.ActivityManager;
import android.content.SharedPreferences;
import android.os.Bundle;
import android.util.DisplayMetrics;
import android.util.Log;
import android.view.ViewGroup;
import android.widget.RelativeLayout;

import org.libsdl.app.SDLActivity;

/**
 * Runs the recompiled game: SDL3 hosts the window, input and audio; libmain.so is the game
 * (Win64 runtime, lifted HouseParty.exe/UnityPlayer/GameAssembly/..., Direct3D 11 via DXVK).
 */
public class HouseActivity extends SDLActivity {
    /** Longest side of the render surface unless the player asked for full resolution. */
    static final int RENDER_MAX = 1280;          // memory: HDRP keeps ~30 screen-size targets
    static final int RENDER_MAX_LOW_RAM = 960;   // <= 9 GB devices: cuts HDRP render-target VRAM
    static final long LOW_RAM_BYTES = 9L << 30;

    @Override protected String[] getLibraries() {
        return new String[] { "SDL3", "main" };
    }

    @Override protected String[] getArguments() {
        return new String[] { Launcher.gameDir(this).getAbsolutePath(), Launcher.userDir(this).getAbsolutePath() };
    }

    /** On-screen pad state for XInput pad 0 (PadView); implemented in android_main.c. */
    static native void nativeSetPad(int buttons, int lt, int rt, int lx, int ly, int rx, int ry);
    /** A click at a relative position of the game surface. */
    static native void nativeTap(float x, float y);
    static native void nativeLook(float dx, float dy);       // relative mouse motion, fractions of the view
    static native boolean nativeCursorShown();

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        if (mSurface == null) return;
        if (mLayout != null)
            mLayout.addView(new PadView(this), new RelativeLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        // HDRP renders every frame at the surface size; a smaller buffer is scaled up by the
        // compositor at no cost, and SDLSurface maps touch coordinates from the view to it.
        SharedPreferences prefs = getSharedPreferences(Launcher.PREFS, MODE_PRIVATE);
        if (prefs.getBoolean(Launcher.PREF_FULL_RES, false)) return;
        ActivityManager am = (ActivityManager) getSystemService(ACTIVITY_SERVICE);
        ActivityManager.MemoryInfo mi = new ActivityManager.MemoryInfo();
        boolean lowRam = false;
        if (am != null) {
            am.getMemoryInfo(mi);
            lowRam = mi.totalMem > 0 && mi.totalMem <= LOW_RAM_BYTES;
        }
        int renderMax = lowRam ? RENDER_MAX_LOW_RAM : RENDER_MAX;
        DisplayMetrics dm = new DisplayMetrics();
        getWindowManager().getDefaultDisplay().getRealMetrics(dm);
        int w = Math.max(dm.widthPixels, dm.heightPixels), h = Math.min(dm.widthPixels, dm.heightPixels);
        if (w <= renderMax) return;
        // Both sides a multiple of 16: with an odd height (1600x999 on a Tab S8 Ultra) the
        // compositor scaled the Vulkan swap chain buffers into a mosaic of displaced blocks.
        int sw = renderMax, sh = Math.round((float) h * renderMax / w / 16f) * 16;
        Log.i("HouseParty", "render surface " + sw + "x" + sh + " (display " + w + "x" + h + (lowRam ? ", low-RAM" : "") + ")");
        mSurface.setLayoutParams(new RelativeLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        mSurface.getHolder().setFixedSize(sw, sh);
        nativeSetenv("W64_RENDER_SIZE", sw + "x" + sh);
    }
}
