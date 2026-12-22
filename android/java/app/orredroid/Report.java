package app.orredroid;

import android.app.ActivityManager;
import android.content.Context;
import android.content.pm.FeatureInfo;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.hardware.display.DisplayManager;
import android.os.Build;
import android.system.Os;
import android.system.OsConstants;
import android.view.Display;
import android.view.InputDevice;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.io.PrintWriter;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.ArrayDeque;
import java.util.Arrays;
import java.util.Date;
import java.util.Locale;

/* One text file for a problem report: the phone, where the games are, each game's log, the newest crash reports and
 * what Android logged for this app (an app reads its own lines without a permission). Nothing from the saves. */
final class Report {
    private Report() { }

    static String fileName() {
        return "OrreDROID-report-" + new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(new Date()) + ".txt";
    }

    static void write(Context context, File documents, OutputStream to) {
        PrintWriter out = new PrintWriter(new java.io.OutputStreamWriter(to, StandardCharsets.UTF_8));
        out.println("OrreDROID problem report, " + new Date());
        try {
            PackageInfo app = context.getPackageManager().getPackageInfo(context.getPackageName(), 0);
            out.println("version " + app.versionName + " (" + app.getLongVersionCode() + ")");
        } catch (PackageManager.NameNotFoundException ignored) { }

        out.println();
        out.println("== phone ==");
        out.println(Build.MANUFACTURER + " / " + Build.BRAND + " / " + Build.MODEL + " (" + Build.DEVICE + ", " + Build.HARDWARE + ")");
        if (Build.VERSION.SDK_INT >= 31) out.println("chip " + Build.SOC_MANUFACTURER + " " + Build.SOC_MODEL);
        out.println("Android " + Build.VERSION.RELEASE + " (API " + Build.VERSION.SDK_INT + "), " + Build.DISPLAY);
        out.println("ABIs " + Arrays.toString(Build.SUPPORTED_ABIS) + ", page size " + Os.sysconf(OsConstants._SC_PAGESIZE));
        PackageInfo web = android.webkit.WebView.getCurrentWebViewPackage();
        out.println("web view " + (web == null ? "(none)" : web.packageName + " " + web.versionName));
        ActivityManager memory = (ActivityManager) context.getSystemService(Context.ACTIVITY_SERVICE);
        if (memory != null) {
            ActivityManager.MemoryInfo info = new ActivityManager.MemoryInfo();
            memory.getMemoryInfo(info);
            out.println("memory " + info.totalMem / (1 << 20) + " MB, " + info.availMem / (1 << 20) + " MB free" + (info.lowMemory ? ", low" : ""));
        }
        for (FeatureInfo feature : context.getPackageManager().getSystemAvailableFeatures()) {
            if (feature.name != null && feature.name.startsWith("android.hardware.vulkan"))
                out.println(feature.name + " " + Integer.toHexString(feature.version));
        }
        out.println("graphics driver " + Driver.describe(context));
        DisplayManager displays = (DisplayManager) context.getSystemService(Context.DISPLAY_SERVICE);
        if (displays != null) {
            for (Display display : displays.getDisplays()) {
                android.graphics.Point size = new android.graphics.Point();
                display.getRealSize(size);
                out.println("display " + display.getDisplayId() + " \"" + display.getName() + "\" " + size.x + "x" + size.y + ", rotation " + display.getRotation());
            }
        }
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice device = InputDevice.getDevice(id);
            if (device == null || device.isVirtual()) continue;
            int sources = device.getSources();
            boolean pad = (sources & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                    || (sources & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
            out.println("input \"" + device.getName() + "\" sources " + Integer.toHexString(sources) + (pad ? " (controller)" : ""));
        }

        out.println();
        out.println("== where the games are ==");
        out.println(documents == null ? "(not known)" : documents.getPath());
        if (documents != null) {
            File[] top = documents.listFiles();
            if (top != null) {
                Arrays.sort(top);
                for (File file : top) out.println("  " + file.getName() + (file.isDirectory() ? "/" : " " + file.length()));
            }
        }

        for (String disc : new String[]{"GC6E01", "GXXE01"}) {
            out.println();
            out.println("== " + disc + " game.log (its end) ==");
            tail(out, new File(new File(context.getFilesDir(), disc), "game.log"), 1500);
            out.println();
            out.println("== " + disc + " freezes and speed ==");
            freezes(out, new File(new File(context.getFilesDir(), disc), "game.log"));
            out.println();
            out.println("== " + disc + " new-shaders.txt (what the game had to make in the middle of a frame) ==");
            tail(out, new File(new File(context.getFilesDir(), disc), "new-shaders.txt"), 400);
            recipes(out, new File(context.getCacheDir(), "sms-port/vk-recipes-" + (disc.equals("GXXE01") ? "xd" : "colosseum") + ".bin"));
        }

        out.println();
        out.println("== crash reports (newest first) ==");
        File[] crashes = documents == null ? null : new File(documents, "colo-port/crashes").listFiles((dir, name) -> name.endsWith(".log"));
        if (crashes == null || crashes.length == 0) out.println("(none)");
        else {
            Arrays.sort(crashes, (a, b) -> Long.compare(b.lastModified(), a.lastModified()));
            for (int i = 0; i < Math.min(3, crashes.length); i++) {
                out.println("-- " + crashes[i].getName());
                tail(out, crashes[i], 600);
            }
        }

        out.println();
        out.println("== Android's log for OrreDROID ==");
        out.flush();
        try {
            Process logcat = new ProcessBuilder("logcat", "-d", "-v", "threadtime", "-t", "5000").redirectErrorStream(true).start();
            try (BufferedReader lines = new BufferedReader(new InputStreamReader(logcat.getInputStream(), StandardCharsets.UTF_8))) {
                for (String line; (line = lines.readLine()) != null;) out.println(line);
            }
        } catch (IOException error) {
            out.println("(couldn't read it: " + error.getMessage() + ")");
        }
        out.flush();
    }

    /* what the freeze check (host/os.c) wrote, from all of the log: a long game's are not in its last lines */
    private static void freezes(PrintWriter out, File file) {
        if (!file.isFile()) { out.println("(no file)"); return; }
        try (BufferedReader lines = new BufferedReader(new InputStreamReader(new FileInputStream(file), StandardCharsets.UTF_8))) {
            boolean inside = false;
            int shown = 0;
            for (String line; shown < 800 && (line = lines.readLine()) != null;) {
                String said = line.replaceFirst("^\\[[0-9.]+\\] ", "");   // (the line's time: host/main.c)
                boolean starts = said.startsWith("freeze:");
                inside = starts || inside && said.startsWith("  ");
                if (inside || said.startsWith("speed:") || said.contains(" waited ")) { out.println(line); shown++; }
            }
            if (shown == 0) out.println("(none)");
        } catch (IOException error) {
            out.println("(couldn't read it: " + error.getMessage() + ")");
        }
    }

    /* the pipelines this device had to make that the game's list lacks (glvk_draw.cpp, pipeline recipes): a small file of
     * drawing states, as text */
    private static void recipes(PrintWriter out, File file) {
        if (!file.isFile() || file.length() == 0 || file.length() > (256 << 10)) return;
        try {
            out.println("-- " + file.getName() + ", base64");
            out.println(android.util.Base64.encodeToString(java.nio.file.Files.readAllBytes(file.toPath()), android.util.Base64.NO_WRAP));
        } catch (IOException error) {
            out.println("(couldn't read it: " + error.getMessage() + ")");
        }
    }

    /* the last lines of a file, at most 2 MB of it */
    private static void tail(PrintWriter out, File file, int count) {
        if (!file.isFile()) { out.println("(no file)"); return; }
        if (file.length() == 0) { out.println("(empty)"); return; }
        try (RandomAccessFile in = new RandomAccessFile(file, "r")) {
            long from = Math.max(0, in.length() - (2 << 20));
            byte[] bytes = new byte[(int) (in.length() - from)];
            in.seek(from);
            in.readFully(bytes);
            ArrayDeque<String> kept = new ArrayDeque<>();
            for (String line : new String(bytes, StandardCharsets.UTF_8).split("\n")) {
                kept.addLast(line);
                if (kept.size() > count) kept.removeFirst();
            }
            for (String line : kept) out.println(line);
        } catch (IOException error) {
            out.println("(couldn't read it: " + error.getMessage() + ")");
        }
    }
}
