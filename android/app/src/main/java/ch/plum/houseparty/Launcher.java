package ch.plum.houseparty;

import android.app.Activity;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.graphics.Typeface;
import android.hardware.Sensor;
import android.hardware.SensorManager;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;
import java.util.Locale;

/**
 * Start screen for House Party Android:
 *  - Official transparent Plum Productions logo (clickable to GitHub)
 *  - 3-way game data discovery & import (SAF folder, ZIP/ZIP64 pack, internal/SD storage, OBB)
 *  - On-Demand Droid-Deck/Drivers DD-Turnip-Emu 1-tap downloader/updater + Custom Vulkan driver (SAF)
 *  - Resolution, Graphics Preset, FPS Cap, Touch Controls, Gyro Aiming (Off / L2 / Always + Sens + Invert Y)
 *  - Save Export/Import (.zip via SAF), Clear JIT & DXVK Cache, 1-Tap Copy Log & Export Log for GitHub
 */
public class Launcher extends Activity {
    private static final int PICK_FOLDER = 1, PICK_PACK = 2, PICK_DRIVER = 3, PICK_EXPORT_LOG = 4,
            PICK_EXPORT_SAVES = 5, PICK_IMPORT_SAVES = 6;
    private static final String PLUM_GITHUB_URL = "https://github.com/zwaetschge";
    static final String PREFS = "houseparty";
    static final String PREF_RES_W = "res_w";
    static final String PREF_PRESET = "preset";
    static final String PREF_FPS = "fps";
    static final String PREF_TOUCH_MODE = "touch_mode";
    static final String PREF_GYRO_MODE = "gyro_mode";
    static final String PREF_GYRO_SENS = "gyro_sens";
    static final String PREF_GYRO_INVERT_Y = "gyro_invert_y";

    private static final int[] RES_CHOICES = { 960, 1280, 1600, 0 };
    private static final int[] FPS_CHOICES = { 30, 60, 0 };
    private static final int[] GYRO_SENS_CHOICES = { 50, 100, 150, 200 };

    private TextView status;
    private ProgressBar bar;
    private Button play, importBtn, packBtn;
    private Button resBtn, presetBtn, fpsBtn, touchBtn;
    private Button gyroBtn, gyroSensBtn, gyroInvBtn;
    private Button clearJitBtn, driverBtn, downloadDdBtn, importDrvBtn, removeDrvBtn;
    private Button copyLogBtn, exportLogBtn, exportSavesBtn, importSavesBtn;
    private CustomDriverManager customDrivers;
    private android.os.ParcelFileDescriptor packFd;
    private GameImporter importer;
    private boolean driverBusy = false;
    private final Handler ui = new Handler(Looper.getMainLooper());

    static File importDir(Activity a) { return new File(a.getExternalFilesDir(null), "game"); }
    static File obbDir(Activity a) { return a.getObbDir(); }

    static File gameDir(Activity a) {
        File[] extDirs = a.getExternalFilesDirs(null);
        if (extDirs != null) {
            for (File root : extDirs) {
                if (root == null) continue;
                File g = new File(root, "game");
                if (GameImporter.installed(g)) return g;
            }
        }
        File[] obbs = a.getObbDirs();
        if (obbs != null) {
            for (File obb : obbs) {
                if (obb != null && GameImporter.installed(obb)) return obb;
            }
        }
        return importDir(a);
    }

    static File bestImportDir(Activity a) {
        File best = importDir(a);
        long bestFree = GameImporter.freeBytes(best);
        File[] extDirs = a.getExternalFilesDirs(null);
        if (extDirs != null) {
            for (File root : extDirs) {
                if (root == null) continue;
                File cand = new File(root, "game");
                try {
                    long free = GameImporter.freeBytes(cand);
                    if (free > bestFree + (2L << 30)) {
                        best = cand;
                        bestFree = free;
                    }
                } catch (Exception ignored) { }
            }
        }
        return best;
    }

    static File userDir(Activity a) { return new File(a.getExternalFilesDir(null), "user"); }
    static File savesDir(Activity a) { return new File(userDir(a), "C/Users/Player/Documents/Eek/House Party"); }
    static File jitCacheDir(Activity a) { return new File(userDir(a), "jit_cache"); }

    private int dp(int v) { return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics()); }

    private boolean hasGyroscope() {
        SensorManager sm = (SensorManager) getSystemService(SENSOR_SERVICE);
        return sm != null && sm.getDefaultSensor(Sensor.TYPE_GYROSCOPE) != null;
    }

    private static long dirSize(File f) {
        if (f == null || !f.exists()) return 0L;
        if (f.isFile()) return f.length();
        File[] list = f.listFiles();
        if (list == null) return 0L;
        long s = 0L;
        for (File c : list) s += dirSize(c);
        return s;
    }

    private static void deleteRecursive(File f) {
        if (f == null || !f.exists()) return;
        File[] list = f.listFiles();
        if (list != null) for (File c : list) deleteRecursive(c);
        f.delete();
    }

    private long dxvkCacheBytes() {
        long s = 0L;
        File[] fs = userDir(this).listFiles();
        if (fs != null) {
            for (File f : fs) {
                if (f.isFile() && (f.getName().endsWith(".dxvk-cache") || f.getName().endsWith(".vkpipeline"))) {
                    s += f.length();
                }
            }
        }
        return s;
    }

    private void deleteDxvkCaches() {
        File[] fs = userDir(this).listFiles();
        if (fs != null) {
            for (File f : fs) {
                if (f.isFile() && (f.getName().endsWith(".dxvk-cache") || f.getName().endsWith(".vkpipeline"))) {
                    f.delete();
                }
            }
        }
    }

    private SharedPreferences prefs() { return getSharedPreferences(PREFS, MODE_PRIVATE); }

    private String resLabel(int w) {
        if (w <= 0) return getString(R.string.res_native);
        if (w == 960) return "540p";
        if (w == 1280) return "720p";
        if (w == 1600) return "900p";
        return w + "px";
    }

    private String presetLabel(int p) {
        if (p <= 0) return getString(R.string.preset_perf);
        if (p >= 2) return getString(R.string.preset_quality);
        return getString(R.string.preset_balanced);
    }

    private String fpsLabel(int fps) {
        return fps <= 0 ? getString(R.string.fps_uncapped) : (fps + " FPS");
    }

    private String touchLabel(String mode) {
        if ("on".equals(mode)) return getString(R.string.touch_on);
        if ("off".equals(mode)) return getString(R.string.touch_off);
        return getString(R.string.touch_auto);
    }

    private String gyroLabel(String mode) {
        if ("aim".equals(mode)) return getString(R.string.gyro_aim);
        if ("always".equals(mode)) return getString(R.string.gyro_always);
        return getString(R.string.gyro_off);
    }

    private void updateSettingButtons() {
        SharedPreferences sp = prefs();
        int w = sp.getInt(PREF_RES_W, HouseActivity.RENDER_MAX);
        int preset = sp.getInt(PREF_PRESET, 1);
        int fps = sp.getInt(PREF_FPS, 60);
        String touch = sp.getString(PREF_TOUCH_MODE, "auto");
        String gyro = sp.getString(PREF_GYRO_MODE, "off");
        int gyroSens = sp.getInt(PREF_GYRO_SENS, 100);
        boolean gyroInv = sp.getBoolean(PREF_GYRO_INVERT_Y, false);
        if (resBtn != null) resBtn.setText(getString(R.string.btn_resolution, resLabel(w)));
        if (presetBtn != null) presetBtn.setText(getString(R.string.btn_preset, presetLabel(preset)));
        if (fpsBtn != null) fpsBtn.setText(getString(R.string.btn_fps, fpsLabel(fps)));
        if (touchBtn != null) touchBtn.setText(getString(R.string.btn_touch, touchLabel(touch)));
        if (gyroBtn != null) gyroBtn.setText(getString(R.string.btn_gyro, gyroLabel(gyro)));
        if (gyroSensBtn != null) {
            gyroSensBtn.setText(getString(R.string.btn_gyro_sens, gyroSens));
            gyroSensBtn.setEnabled(!"off".equals(gyro));
        }
        if (gyroInvBtn != null) {
            gyroInvBtn.setText(getString(R.string.btn_gyro_inv, getString(gyroInv ? R.string.gyro_inverted : R.string.gyro_norm)));
            gyroInvBtn.setEnabled(!"off".equals(gyro));
        }
    }

    private void updateJitCacheButton() {
        if (clearJitBtn == null) return;
        long bytes = dirSize(jitCacheDir(this)) + dxvkCacheBytes();
        String sz = bytes <= 0L
                ? getString(R.string.status_jit_cache_empty)
                : String.format(Locale.ROOT, "%.1f MB", bytes / (1024.0 * 1024.0));
        clearJitBtn.setText(getString(R.string.btn_clear_jit_cache, sz));
        clearJitBtn.setEnabled(bytes > 0L);
    }

    private void updateDriverControls() {
        if (driverBtn == null || customDrivers == null) return;
        String mode = customDrivers.getMode();
        String modeLabel;
        if ("system".equals(mode)) {
            modeLabel = getString(R.string.drv_mode_system);
        } else if ("turnip".equals(mode)) {
            modeLabel = customDrivers.hasDdTurnip()
                    ? getString(R.string.drv_mode_turnip, customDrivers.getDdVersion())
                    : getString(R.string.drv_mode_turnip_none);
        } else if ("custom".equals(mode)) {
            modeLabel = customDrivers.hasInstalled()
                    ? getString(R.string.drv_mode_custom, customDrivers.getName())
                    : getString(R.string.drv_mode_custom_none);
        } else {
            modeLabel = customDrivers.hasDdTurnip()
                    ? getString(R.string.drv_mode_auto_dd, customDrivers.getDdVersion())
                    : getString(R.string.drv_mode_auto);
        }
        driverBtn.setText(getString(R.string.btn_vulkan_driver, modeLabel));
        driverBtn.setEnabled(!driverBusy);

        if (downloadDdBtn != null) {
            if (customDrivers.hasDdTurnip()) {
                downloadDdBtn.setText(getString(R.string.btn_update_turnip, customDrivers.getDdVersion()));
            } else {
                downloadDdBtn.setText(R.string.btn_download_turnip);
            }
            downloadDdBtn.setEnabled(!driverBusy);
        }
        if (importDrvBtn != null) importDrvBtn.setEnabled(!driverBusy);
        if (removeDrvBtn != null) {
            boolean has = customDrivers.hasInstalled();
            removeDrvBtn.setVisibility(has ? View.VISIBLE : View.GONE);
            if (has) removeDrvBtn.setText(getString(R.string.btn_remove_driver, customDrivers.getName()));
            removeDrvBtn.setEnabled(!driverBusy);
        }
    }

    private void cycleDriverMode() {
        String[] modes = { "auto", "turnip", "system", "custom" };
        String cur = customDrivers.getMode();
        int idx = 0;
        for (int i = 0; i < modes.length; i++) if (modes[i].equals(cur)) idx = i;
        customDrivers.setMode(modes[(idx + 1) % modes.length]);
        updateDriverControls();
    }

    private void downloadDroidDeckTurnip() {
        if (driverBusy) return;
        driverBusy = true;
        updateDriverControls();
        bar.setVisibility(View.VISIBLE);
        bar.setProgress(0);
        status.setText(R.string.drv_downloading);
        new Thread(() -> {
            CustomDriverManager.Result r = customDrivers.downloadLatestDroidDeckTurnip((msg, pct) -> ui.post(() -> {
                status.setText(msg);
                bar.setProgress(Math.max(0, Math.min(1000, pct * 10)));
            }));
            ui.post(() -> {
                driverBusy = false;
                bar.setVisibility(View.GONE);
                updateDriverControls();
                status.setText(r.message);
            });
        }, "dd-turnip-dl").start();
    }

    private void pickCustomDriver() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("*/*");
        try {
            startActivityForResult(i, PICK_DRIVER);
        } catch (Exception e) {
            status.setText(getString(R.string.drv_err_read, String.valueOf(e.getMessage())));
        }
    }

    private String buildDiagnosticHeader() {
        String abi = android.os.Build.SUPPORTED_ABIS.length > 0 ? android.os.Build.SUPPORTED_ABIS[0] : "?";
        String ddInfo = customDrivers.hasDdTurnip()
                ? (customDrivers.getDdName() + " [" + customDrivers.getDdDescription() + "]")
                : "not installed";
        String customInfo = customDrivers.hasInstalled()
                ? (customDrivers.getName() + " (" + customDrivers.getPath() + ")")
                : "none";
        String lastNative = readSmallFile(new File(userDir(this), "vk_driver_active.txt"), "(not started yet)").trim();
        SharedPreferences sp = prefs();
        int w = sp.getInt(PREF_RES_W, HouseActivity.RENDER_MAX);
        int preset = sp.getInt(PREF_PRESET, 1);
        int fps = sp.getInt(PREF_FPS, 60);
        String gyro = sp.getString(PREF_GYRO_MODE, "off");
        int gyroSens = sp.getInt(PREF_GYRO_SENS, 100);
        return "=== House Party Android Diagnostics ===\n"
                + "App: " + BuildConfig.VERSION_NAME + " (versionCode=" + BuildConfig.VERSION_CODE
                + ", mode=" + (BuildConfig.LAZY_JIT ? "Clean-Room Lazy JIT" : "Self-Build AOT") + ")\n"
                + "Device: " + android.os.Build.MANUFACTURER + " " + android.os.Build.MODEL
                + " (Android " + android.os.Build.VERSION.RELEASE + ", SDK " + android.os.Build.VERSION.SDK_INT + ", ABI " + abi + ")\n"
                + "Graphics: res=" + resLabel(w) + ", preset=" + presetLabel(preset)
                + ", fps=" + fpsLabel(fps) + ", gyro=" + gyro + "(" + gyroSens + "%)\n"
                + "Vulkan Driver Config: " + customDrivers.getMode() + " | DD-Turnip: " + ddInfo + " | Custom: " + customInfo + "\n"
                + "Vulkan Driver Active: " + lastNative + "\n"
                + "=======================================\n";
    }

    private void copyDiagnosticLog() {
        String header = buildDiagnosticHeader();
        String body = LogExporter.readFilteredTail(new File(userDir(this), "runtime.log"), 100);
        android.content.ClipboardManager cm = (android.content.ClipboardManager) getSystemService(CLIPBOARD_SERVICE);
        if (cm != null) {
            cm.setPrimaryClip(android.content.ClipData.newPlainText("House Party log", header + body));
        }
        status.setText(R.string.status_log_copied);
    }

    private void exportDiagnosticLog() {
        Intent i = LogExporter.createExportIntent("house-party");
        try {
            startActivityForResult(i, PICK_EXPORT_LOG);
        } catch (Exception e) {
            status.setText(getString(R.string.status_log_export_failed, String.valueOf(e.getMessage())));
        }
    }

    private void exportSavesZip() {
        File sd = savesDir(this);
        if (!sd.isDirectory() || sd.listFiles() == null || sd.listFiles().length == 0) {
            status.setText(R.string.status_saves_empty);
            return;
        }
        String ts = new java.text.SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(new java.util.Date());
        Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("application/zip");
        i.putExtra(Intent.EXTRA_TITLE, "house-party-saves-" + ts + ".zip");
        try {
            startActivityForResult(i, PICK_EXPORT_SAVES);
        } catch (Exception e) {
            status.setText(getString(R.string.status_saves_failed, String.valueOf(e.getMessage())));
        }
    }

    private void importSavesZip() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("*/*");
        i.putExtra(Intent.EXTRA_MIME_TYPES, new String[] { "application/zip", "application/x-zip-compressed", "application/octet-stream" });
        try {
            startActivityForResult(i, PICK_IMPORT_SAVES);
        } catch (Exception e) {
            status.setText(getString(R.string.status_saves_failed, String.valueOf(e.getMessage())));
        }
    }

    private static int zipDirRecursive(File root, File cur, java.util.zip.ZipOutputStream zos, byte[] buf) throws Exception {
        File[] list = cur.listFiles();
        if (list == null) return 0;
        int count = 0;
        String base = root.getCanonicalPath() + File.separator;
        for (File f : list) {
            if (f.isDirectory()) {
                count += zipDirRecursive(root, f, zos, buf);
            } else if (f.isFile()) {
                String canon = f.getCanonicalPath();
                if (!canon.startsWith(base)) continue;
                String rel = canon.substring(base.length()).replace('\\', '/');
                zos.putNextEntry(new java.util.zip.ZipEntry(rel));
                try (java.io.FileInputStream in = new java.io.FileInputStream(f)) {
                    int n;
                    while ((n = in.read(buf)) > 0) zos.write(buf, 0, n);
                }
                zos.closeEntry();
                count++;
            }
        }
        return count;
    }

    private static void copyDirTree(File src, File dst, byte[] buf) throws Exception {
        if (!src.exists()) return;
        if (src.isDirectory()) {
            dst.mkdirs();
            File[] fs = src.listFiles();
            if (fs != null) for (File c : fs) copyDirTree(c, new File(dst, c.getName()), buf);
        } else {
            File p = dst.getParentFile();
            if (p != null) p.mkdirs();
            try (java.io.FileInputStream in = new java.io.FileInputStream(src);
                 java.io.FileOutputStream out = new java.io.FileOutputStream(dst)) {
                int n;
                while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
            }
        }
    }

    private static String readSmallFile(File f, String fallback) {
        if (!f.isFile()) return fallback;
        try (java.io.FileInputStream in = new java.io.FileInputStream(f)) {
            byte[] buf = new byte[(int) Math.min(f.length(), 2048L)];
            int n = in.read(buf);
            return n > 0 ? new String(buf, 0, n, java.nio.charset.StandardCharsets.UTF_8) : fallback;
        } catch (Exception e) {
            return fallback;
        }
    }

    private boolean checkBootFallbackNotice() {
        File fb = new File(userDir(this), ".vk_fallback_notice");
        if (!fb.isFile()) return false;
        String skipped = readSmallFile(fb, "Vulkan driver").trim();
        fb.delete();
        status.setText(getString(R.string.drv_boot_fallback, skipped.isEmpty() ? "Vulkan driver" : skipped));
        return true;
    }

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        if (!isTaskRoot() && Intent.ACTION_MAIN.equals(getIntent().getAction())
                && getIntent().hasCategory(Intent.CATEGORY_LAUNCHER)) {
            finish();
            return;
        }
        importDir(this).mkdirs();
        userDir(this).mkdirs();
        customDrivers = new CustomDriverManager(this, prefs());

        int bgColor = Color.rgb(24, 18, 30);
        LinearLayout outer = new LinearLayout(this);
        outer.setOrientation(LinearLayout.VERTICAL);
        final int padH = dp(20), padV = dp(12);
        outer.setPadding(padH, padV, padH, padV);
        outer.setBackgroundColor(bgColor);

        /* Two-column landscape layout: controls on the left, large legible Plum Productions logo (>= 190 dp) on the right above the fold. */
        LinearLayout split = new LinearLayout(this);
        split.setOrientation(LinearLayout.HORIZONTAL);
        split.setBaselineAligned(false);
        split.setGravity(Gravity.CENTER_VERTICAL);

        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        split.addView(col, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        LinearLayout titleCol = new LinearLayout(this);
        titleCol.setOrientation(LinearLayout.VERTICAL);
        titleCol.setPadding(0, 0, 0, dp(4));
        TextView title = new TextView(this);
        title.setText(R.string.app_name);
        title.setTextColor(Color.rgb(255, 214, 120));
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 26);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        titleCol.addView(title);

        TextView sub = new TextView(this);
        sub.setText(getString(BuildConfig.LAZY_JIT ? R.string.subtitle_lazy : R.string.subtitle_aot, BuildConfig.VERSION_NAME));
        sub.setTextColor(Color.rgb(196, 184, 210));
        sub.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        titleCol.addView(sub);
        col.addView(titleCol);

        status = new TextView(this);
        status.setTextColor(Color.rgb(235, 232, 240));
        status.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        status.setPadding(0, 0, 0, dp(6));
        col.addView(status);

        bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        bar.setMax(1000);
        bar.setVisibility(View.GONE);
        col.addView(bar, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, dp(12)));

        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setBaselineAligned(false);
        row.setPadding(0, dp(4), 0, 0);
        play = new Button(this);
        play.setText(R.string.btn_play);
        play.setOnClickListener(v -> startGame());
        importBtn = new Button(this);
        importBtn.setText(R.string.btn_import_folder);
        importBtn.setOnClickListener(v -> pickFolder());
        packBtn = new Button(this);
        packBtn.setText(R.string.btn_import_pack);
        packBtn.setOnClickListener(v -> pickPack());
        row.addView(play, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 0.9f));
        row.addView(importBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1.0f));
        row.addView(packBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1.2f));
        col.addView(row);

        LinearLayout gfxRow = new LinearLayout(this);
        gfxRow.setOrientation(LinearLayout.HORIZONTAL);
        gfxRow.setBaselineAligned(false);
        LinearLayout.LayoutParams glp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        glp.topMargin = dp(6);
        resBtn = new Button(this);
        resBtn.setOnClickListener(v -> {
            int cur = prefs().getInt(PREF_RES_W, HouseActivity.RENDER_MAX);
            int idx = 1;
            for (int i = 0; i < RES_CHOICES.length; i++) if (RES_CHOICES[i] == cur) idx = i;
            prefs().edit().putInt(PREF_RES_W, RES_CHOICES[(idx + 1) % RES_CHOICES.length]).apply();
            updateSettingButtons();
        });
        presetBtn = new Button(this);
        presetBtn.setOnClickListener(v -> {
            int next = (prefs().getInt(PREF_PRESET, 1) + 1) % 3;
            prefs().edit().putInt(PREF_PRESET, next).apply();
            updateSettingButtons();
        });
        fpsBtn = new Button(this);
        fpsBtn.setOnClickListener(v -> {
            int cur = prefs().getInt(PREF_FPS, 60);
            int idx = 1;
            for (int i = 0; i < FPS_CHOICES.length; i++) if (FPS_CHOICES[i] == cur) idx = i;
            prefs().edit().putInt(PREF_FPS, FPS_CHOICES[(idx + 1) % FPS_CHOICES.length]).apply();
            updateSettingButtons();
        });
        touchBtn = new Button(this);
        touchBtn.setOnClickListener(v -> {
            String cur = prefs().getString(PREF_TOUCH_MODE, "auto");
            String next = "auto".equals(cur) ? "on" : ("on".equals(cur) ? "off" : "auto");
            prefs().edit().putString(PREF_TOUCH_MODE, next).apply();
            updateSettingButtons();
        });
        gfxRow.addView(resBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1.0f));
        gfxRow.addView(presetBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1.0f));
        gfxRow.addView(fpsBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1.0f));
        gfxRow.addView(touchBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1.0f));
        col.addView(gfxRow, glp);

        LinearLayout drvRow = new LinearLayout(this);
        drvRow.setOrientation(LinearLayout.HORIZONTAL);
        drvRow.setBaselineAligned(false);
        LinearLayout.LayoutParams dlp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        dlp.topMargin = dp(6);
        driverBtn = new Button(this);
        driverBtn.setOnClickListener(v -> cycleDriverMode());
        downloadDdBtn = new Button(this);
        downloadDdBtn.setOnClickListener(v -> downloadDroidDeckTurnip());
        importDrvBtn = new Button(this);
        importDrvBtn.setText(R.string.btn_import_driver);
        importDrvBtn.setOnClickListener(v -> pickCustomDriver());
        removeDrvBtn = new Button(this);
        removeDrvBtn.setOnClickListener(v -> {
            customDrivers.removeCustom();
            updateDriverControls();
            status.setText(R.string.drv_removed);
        });
        drvRow.addView(driverBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1.25f));
        drvRow.addView(downloadDdBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1.15f));
        drvRow.addView(importDrvBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1.0f));
        drvRow.addView(removeDrvBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 0.85f));
        col.addView(drvRow, dlp);
        updateDriverControls();

        LinearLayout ctrlRow = new LinearLayout(this);
        ctrlRow.setOrientation(LinearLayout.HORIZONTAL);
        ctrlRow.setBaselineAligned(false);
        LinearLayout.LayoutParams ctrlLp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        ctrlLp.topMargin = dp(6);
        if (hasGyroscope()) {
            gyroBtn = new Button(this);
            gyroBtn.setOnClickListener(v -> {
                String cur = prefs().getString(PREF_GYRO_MODE, "off");
                String next = "off".equals(cur) ? "aim" : ("aim".equals(cur) ? "always" : "off");
                prefs().edit().putString(PREF_GYRO_MODE, next).apply();
                updateSettingButtons();
            });
            gyroSensBtn = new Button(this);
            gyroSensBtn.setOnClickListener(v -> {
                int cur = prefs().getInt(PREF_GYRO_SENS, 100);
                int idx = 1;
                for (int i = 0; i < GYRO_SENS_CHOICES.length; i++) if (GYRO_SENS_CHOICES[i] == cur) idx = i;
                prefs().edit().putInt(PREF_GYRO_SENS, GYRO_SENS_CHOICES[(idx + 1) % GYRO_SENS_CHOICES.length]).apply();
                updateSettingButtons();
            });
            gyroInvBtn = new Button(this);
            gyroInvBtn.setOnClickListener(v -> {
                boolean next = !prefs().getBoolean(PREF_GYRO_INVERT_Y, false);
                prefs().edit().putBoolean(PREF_GYRO_INVERT_Y, next).apply();
                updateSettingButtons();
            });
            ctrlRow.addView(gyroBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1.0f));
            ctrlRow.addView(gyroSensBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 0.9f));
            ctrlRow.addView(gyroInvBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 0.9f));
        }
        exportSavesBtn = new Button(this);
        exportSavesBtn.setText(R.string.btn_export_saves);
        exportSavesBtn.setOnClickListener(v -> exportSavesZip());
        importSavesBtn = new Button(this);
        importSavesBtn.setText(R.string.btn_import_saves);
        importSavesBtn.setOnClickListener(v -> importSavesZip());
        ctrlRow.addView(exportSavesBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1.0f));
        ctrlRow.addView(importSavesBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1.0f));
        col.addView(ctrlRow, ctrlLp);
        updateSettingButtons();

        LinearLayout utilRow = new LinearLayout(this);
        utilRow.setOrientation(LinearLayout.HORIZONTAL);
        utilRow.setBaselineAligned(false);
        LinearLayout.LayoutParams ulp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        ulp.topMargin = dp(6);
        clearJitBtn = new Button(this);
        clearJitBtn.setOnClickListener(v -> {
            deleteRecursive(jitCacheDir(this));
            deleteDxvkCaches();
            updateJitCacheButton();
            status.setText(R.string.status_jit_cache_cleared);
        });
        copyLogBtn = new Button(this);
        copyLogBtn.setText(R.string.btn_copy_log);
        copyLogBtn.setOnClickListener(v -> copyDiagnosticLog());
        exportLogBtn = new Button(this);
        exportLogBtn.setText(R.string.btn_export_log);
        exportLogBtn.setOnClickListener(v -> exportDiagnosticLog());
        utilRow.addView(clearJitBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1.1f));
        utilRow.addView(copyLogBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1.0f));
        utilRow.addView(exportLogBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1.0f));
        col.addView(utilRow, ulp);
        updateJitCacheButton();

        /* Right side column: official trimmed transparent Plum Productions logo at 200 dp height (URL crystal-clear above the fold). */
        LinearLayout logoCol = new LinearLayout(this);
        logoCol.setOrientation(LinearLayout.VERTICAL);
        logoCol.setGravity(Gravity.CENTER);
        LinearLayout.LayoutParams lcp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lcp.leftMargin = dp(16);
        ImageView logo = new ImageView(this);
        logo.setImageResource(R.drawable.plum_productions_logo);
        logo.setAdjustViewBounds(true);
        logo.setScaleType(ImageView.ScaleType.FIT_CENTER);
        logo.setContentDescription(getString(R.string.plum_logo_desc));
        logo.setOnClickListener(v -> {
            try {
                startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(PLUM_GITHUB_URL)));
            } catch (Exception ignored) { }
        });
        logoCol.addView(logo, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, dp(200)));
        split.addView(logoCol, lcp);
        outer.addView(split);

        TextView help = new TextView(this);
        help.setTextColor(Color.rgb(165, 155, 178));
        help.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        help.setPadding(0, dp(8), 0, 0);
        help.setText(getString(R.string.help_text,
                importDir(this).getAbsolutePath(),
                obbDir(this) != null ? obbDir(this).getAbsolutePath() : "Android/obb/ch.plum.houseparty",
                userDir(this).getAbsolutePath()));
        outer.addView(help);

        ScrollView sv = new ScrollView(this);
        sv.setFillViewport(true);
        sv.setBackgroundColor(bgColor);
        sv.addView(outer);
        sv.setOnApplyWindowInsetsListener((v, insets) -> {
            if (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.R) {
                android.graphics.Insets sys = insets.getInsets(
                        android.view.WindowInsets.Type.systemBars() | android.view.WindowInsets.Type.displayCutout());
                outer.setPadding(padH + sys.left, padV + sys.top, padH + sys.right, padV + sys.bottom);
            } else {
                outer.setPadding(padH + insets.getSystemWindowInsetLeft(),
                        padV + insets.getSystemWindowInsetTop(),
                        padH + insets.getSystemWindowInsetRight(),
                        padV + insets.getSystemWindowInsetBottom());
            }
            return insets;
        });
        setContentView(sv);
        refresh();
        checkBootFallbackNotice();
    }

    @Override protected void onResume() {
        super.onResume();
        updateSettingButtons();
        updateJitCacheButton();
        updateDriverControls();
        if (play != null && importer == null && !driverBusy) {
            refresh();
            checkBootFallbackNotice();
        }
    }

    private void refresh() {
        File gd = gameDir(this);
        boolean ok = GameImporter.installed(gd);
        File pack = ok ? null : GameImporter.findPack(obbDir(this), GameImporter.HUB_FALLBACK);
        if (pack != null && importer == null) { unpack(pack, pack::delete); return; }
        play.setEnabled(ok);
        if (ok) {
            String src;
            if (gd.equals(importDir(this))) src = getString(R.string.status_source_imported);
            else if (obbDir(this) != null && gd.equals(obbDir(this))) src = getString(R.string.status_source_hub);
            else src = getString(R.string.status_source_sdcard);
            status.setText(getString(R.string.status_data_found, src));
        } else {
            status.setText(R.string.status_no_data);
        }
    }

    private void unpack(File pack, Runnable afterwards) {
        play.setEnabled(false);
        importBtn.setEnabled(false);
        packBtn.setEnabled(false);
        bar.setVisibility(View.VISIBLE);
        importer = new GameImporter(this, bestImportDir(this), (file, done, total, bps) -> ui.post(() -> {
            bar.setProgress(total > 0 ? (int) (done * 1000 / total) : 0);
            String rate = bps > 0 ? String.format(Locale.ROOT, " (%.0f MB/s)", bps / 1e6) : "";
            status.setText(getString(R.string.progress_extracting, file, done / 1e9, total / 1e9, rate));
        }));
        final GameImporter imp = importer;
        final android.os.ParcelFileDescriptor pfd = packFd;
        new Thread(() -> {
            GameImporter.Result r;
            if (pfd != null) {
                try (java.io.FileInputStream fis = new java.io.FileInputStream(pfd.getFileDescriptor())) {
                    r = imp.extractPack(fis.getChannel(), afterwards);
                } catch (Exception e) {
                    r = new GameImporter.Result(false, getString(R.string.imp_extract_failed, String.valueOf(e.getMessage())));
                }
            } else {
                r = imp.extractPack(pack, afterwards);
            }
            final GameImporter.Result res = r;
            ui.post(() -> {
                importer = null;
                if (packFd != null) { try { packFd.close(); } catch (Exception ignored) { } packFd = null; }
                bar.setVisibility(View.GONE);
                importBtn.setEnabled(true);
                packBtn.setEnabled(true);
                boolean ok = GameImporter.installed(gameDir(this));
                play.setEnabled(ok);
                status.setText(ok ? getString(R.string.status_ready_to_play, res.message) : res.message);
            });
        }, "unpack").start();
    }

    private void startGame() {
        startActivity(new Intent(this, HouseActivity.class));
    }

    private void pickPack() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("*/*");
        i.putExtra(Intent.EXTRA_MIME_TYPES, new String[] { "application/zip", "application/x-zip-compressed", "application/octet-stream" });
        startActivityForResult(i, PICK_PACK);
    }

    private void pickFolder() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        startActivityForResult(i, PICK_FOLDER);
    }

    @Override protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (req == PICK_EXPORT_SAVES) {
            if (res != RESULT_OK || data == null || data.getData() == null) return;
            final Uri dst = data.getData();
            final File sd = savesDir(this);
            status.setText(R.string.status_saves_exporting);
            new Thread(() -> {
                try {
                    java.io.ByteArrayOutputStream baos = new java.io.ByteArrayOutputStream();
                    int count;
                    try (java.util.zip.ZipOutputStream zos = new java.util.zip.ZipOutputStream(baos)) {
                        count = zipDirRecursive(sd, sd, zos, new byte[32768]);
                    }
                    if (count == 0) {
                        ui.post(() -> status.setText(R.string.status_saves_empty));
                        return;
                    }
                    byte[] zipBytes = baos.toByteArray();
                    try (java.io.OutputStream os = getContentResolver().openOutputStream(dst, "wt")) {
                        if (os == null) throw new java.io.IOException("cannot open destination");
                        os.write(zipBytes);
                        os.flush();
                    }
                    final int fc = count;
                    final long kb = Math.max(1L, (zipBytes.length + 1023L) / 1024L);
                    ui.post(() -> status.setText(getString(R.string.status_saves_exported, fc, kb)));
                } catch (Exception e) {
                    ui.post(() -> status.setText(getString(R.string.status_saves_failed, String.valueOf(e.getMessage()))));
                }
            }, "save-export").start();
            return;
        }
        if (req == PICK_IMPORT_SAVES) {
            if (res != RESULT_OK || data == null || data.getData() == null) return;
            final Uri src = data.getData();
            final File sd = savesDir(this);
            final File stage = new File(getCacheDir(), "saves_import_stage");
            final File backup = new File(userDir(this), "HousePartySaves.bak");
            status.setText(R.string.status_saves_importing);
            new Thread(() -> {
                try {
                    deleteRecursive(stage);
                    stage.mkdirs();
                    String stageCanon = stage.getCanonicalPath() + File.separator;
                    int count = 0;
                    byte[] buf = new byte[32768];
                    try (java.io.InputStream in = getContentResolver().openInputStream(src);
                         java.util.zip.ZipInputStream zis = new java.util.zip.ZipInputStream(in)) {
                        java.util.zip.ZipEntry ze;
                        while ((ze = zis.getNextEntry()) != null) {
                            if (ze.isDirectory()) continue;
                            String name = ze.getName().replace('\\', '/');
                            while (name.startsWith("/")) name = name.substring(1);
                            if (name.isEmpty() || name.contains("..")) continue;
                            File out = new File(stage, name);
                            if (!out.getCanonicalPath().startsWith(stageCanon)) continue;
                            File p = out.getParentFile();
                            if (p != null) p.mkdirs();
                            try (java.io.FileOutputStream fos = new java.io.FileOutputStream(out)) {
                                int n;
                                while ((n = zis.read(buf)) > 0) fos.write(buf, 0, n);
                            }
                            count++;
                        }
                    }
                    if (count == 0) throw new java.io.IOException("ZIP archive contains no save files");
                    if (sd.isDirectory()) {
                        deleteRecursive(backup);
                        copyDirTree(sd, backup, buf);
                    }
                    sd.mkdirs();
                    copyDirTree(stage, sd, buf);
                    final int fc = count;
                    ui.post(() -> status.setText(getString(R.string.status_saves_imported, fc)));
                } catch (Exception e) {
                    ui.post(() -> status.setText(getString(R.string.status_saves_failed, String.valueOf(e.getMessage()))));
                } finally {
                    deleteRecursive(stage);
                }
            }, "save-import").start();
            return;
        }
        if (req == PICK_EXPORT_LOG) {
            if (res != RESULT_OK || data == null || data.getData() == null) return;
            final Uri dst = data.getData();
            final String hdr = buildDiagnosticHeader();
            final File udir = userDir(this);
            status.setText(R.string.status_log_exporting);
            new Thread(() -> {
                try {
                    String content = LogExporter.buildFullExport(hdr, udir, "runtime.log");
                    long n = LogExporter.writeToUri(getContentResolver(), dst, content);
                    ui.post(() -> status.setText(getString(R.string.status_log_exported, Math.max(1L, (n + 1023L) / 1024L))));
                } catch (Exception e) {
                    ui.post(() -> status.setText(getString(R.string.status_log_export_failed, String.valueOf(e.getMessage()))));
                }
            }, "log-export").start();
            return;
        }
        if (req == PICK_DRIVER) {
            if (res != RESULT_OK || data == null || data.getData() == null) return;
            final Uri drvUri = data.getData();
            status.setText(R.string.drv_importing);
            new Thread(() -> {
                CustomDriverManager.Result r = customDrivers.importUri(drvUri);
                ui.post(() -> {
                    updateDriverControls();
                    status.setText(r.message);
                });
            }, "drv-import").start();
            return;
        }
        if (req == PICK_PACK && res == RESULT_OK && data != null && data.getData() != null) {
            Uri doc = data.getData();
            try {
                packFd = getContentResolver().openFileDescriptor(doc, "r");
                if (packFd == null) { status.setText(R.string.status_pack_unreadable); return; }
                unpack(null, null);
            } catch (Exception e) {
                status.setText(getString(R.string.status_pack_unreadable_err, String.valueOf(e.getMessage())));
            }
            return;
        }
        if (req != PICK_FOLDER || res != RESULT_OK || data == null || data.getData() == null) return;
        Uri tree = data.getData();
        play.setEnabled(false);
        importBtn.setEnabled(false);
        packBtn.setEnabled(false);
        bar.setVisibility(View.VISIBLE);
        importer = new GameImporter(this, bestImportDir(this), (file, done, total, bps) -> ui.post(() -> {
            bar.setProgress(total > 0 ? (int) (done * 1000 / total) : 0);
            String rate = bps > 0 ? String.format(Locale.ROOT, " (%.0f MB/s)", bps / 1e6) : "";
            status.setText(getString(R.string.progress_copying, file, done / 1e9, total / 1e9, rate));
        }));
        new Thread(() -> {
            GameImporter.Result r = importer.importTree(tree);
            ui.post(() -> {
                importer = null;
                bar.setVisibility(View.GONE);
                importBtn.setEnabled(true);
                packBtn.setEnabled(true);
                refresh();
                if (!r.ok || !GameImporter.installed(gameDir(this))) status.setText(r.message);
                else status.setText(getString(R.string.status_ready_to_play, r.message));
            });
        }, "import").start();
    }
}
