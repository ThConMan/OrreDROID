package app.orredroid;

import android.app.ActivityManager;
import android.app.ApplicationExitInfo;
import android.content.Context;
import android.content.pm.PackageManager;
import android.os.Build;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.List;

/* Which graphics driver the games use on a Qualcomm chip: the device's own, or Mesa's Turnip, which the app carries.
 * The files in the driver folder:
 *   choice   what the player picked: auto, turnip, own or added:<id>, one they added (start.js writes it)
 *   added    the drivers they added (DriverPackage.java)
 *   state    "starting" from before the game opens Turnip until it has shown a few seconds of pictures, then "fine", or
 *            "failed" when Turnip couldn't start (glvk_device.cpp writes them). While it says failed, the device's own
 *            is used
 *   closed   the player closed a game that was still starting on Turnip: once is their business, twice is a failure */
final class Driver {
    private Driver() { }

    private static final String TURNIP = "libvulkan_turnip.so";

    static File folder(Context context) { return new File(context.getFilesDir(), "driver"); }

    /* Turnip drives Adreno only, and through this device file */
    static boolean offered(Context context) {
        return new File("/dev/kgsl-3d0").exists() && new File(context.getApplicationInfo().nativeLibraryDir, TURNIP).isFile();
    }

    /* The AYN Thor and Odin 2 (Adreno 740): their driver from 2023 loses text and pictures. Other devices keep their own
     * driver unless the player picks Turnip: this build of it is known to hang some older Adrenos */
    static boolean usual() {
        return "AYN".equalsIgnoreCase(Build.MANUFACTURER) && Build.SOC_MODEL.contains("8550");
    }

    static String choice(Context context) {
        String said = read(new File(folder(context), "choice"));
        if (said.startsWith("added:") && DriverPackage.library(context, said.substring(6)) != null) return said;
        return said.equals("turnip") || said.equals("own") ? said : "auto";
    }

    static boolean failed(Context context) { return read(new File(folder(context), "state")).startsWith("failed"); }

    /* What came of the last start: called before a game starts, and when one has ended */
    static void settle(Context context) {
        File state = new File(folder(context), "state"), closed = new File(folder(context), "closed");
        if (!state.isFile()) return;
        try {   // a new version of the app tries again
            if (state.lastModified() < context.getPackageManager().getPackageInfo(context.getPackageName(), 0).lastUpdateTime) {
                state.delete();
                closed.delete();
                return;
            }
        } catch (PackageManager.NameNotFoundException ignored) { }
        if (!read(state).startsWith("starting")) { closed.delete(); return; }
        int reason = endedBy(context, state.lastModified());
        boolean players = reason == ApplicationExitInfo.REASON_USER_REQUESTED || reason == ApplicationExitInfo.REASON_USER_STOPPED
                || reason == ApplicationExitInfo.REASON_LOW_MEMORY;
        if (players && !closed.isFile()) {
            write(closed, "once");
            state.delete();
        } else {
            write(state, "failed: the game ended while the driver was starting (" + reason + ")");
            closed.delete();
        }
    }

    /* why the game that was starting ended, or -1 (the device itself restarted, for one) */
    private static int endedBy(Context context, long since) {
        ActivityManager manager = (ActivityManager) context.getSystemService(Context.ACTIVITY_SERVICE);
        if (manager == null) return -1;
        List<ApplicationExitInfo> ends = manager.getHistoricalProcessExitReasons(context.getPackageName(), 0, 0);
        for (ApplicationExitInfo end : ends) {   // (newest first)
            String who = end.getProcessName();
            if (who != null && (who.endsWith(":colosseum") || who.endsWith(":xd")) && end.getTimestamp() >= since) return end.getReason();
        }
        return -1;
    }

    static boolean used(Context context) {
        if (!offered(context) || failed(context)) return false;
        String choice = choice(context);
        return choice.equals("turnip") || choice.startsWith("added:") || choice.equals("auto") && usual();
    }

    /* the game's settings for it */
    static String[] settings(Context context) {
        if (!offered(context)) return new String[0];
        folder(context).mkdirs();
        settle(context);
        String libraries = context.getApplicationInfo().nativeLibraryDir + "/";
        if (!used(context)) {   // Turnip, only if the device's own can't run the games at all (Snapdragon 865, for one)
            if (failed(context)) return new String[0];
            return new String[]{"SMS_VK_DRIVER_SPARE", libraries + TURNIP, "SMS_VK_DRIVER_HOOKS", libraries,
                    "SMS_VK_DRIVER_STATE", new File(folder(context), "state").getPath()};
        }
        String choice = choice(context), driver = libraries + TURNIP, turnip = "1";
        if (choice.startsWith("added:")) {
            driver = DriverPackage.library(context, choice.substring(6)).getPath();
            turnip = DriverPackage.turnip(context, choice.substring(6)) ? "1" : "0";
        }
        return new String[]{"SMS_VK_DRIVER", driver, "SMS_VK_DRIVER_HOOKS", libraries, "SMS_VK_DRIVER_TURNIP", turnip,
                "SMS_VK_DRIVER_STATE", new File(folder(context), "state").getPath()};
    }

    static String describe(Context context) {
        if (!offered(context)) return "the device's own (no other to pick)";
        String choice = choice(context);
        String added = choice.startsWith("added:") ? DriverPackage.name(context, choice.substring(6)) : null;
        boolean instead = !used(context) && read(new File(folder(context), "state")).equals("fine");
        return (instead ? "Turnip, as the device's own can't run the games" : !used(context) ? "the device's own" : added != null ? "added" : "Turnip, the app's") + ", picked: " + (added != null ? added : choice) + ", state: "
                + (new File(folder(context), "state").isFile() ? read(new File(folder(context), "state")) : "not tried");
    }

    private static String read(File file) {
        try { return file.isFile() ? new String(Files.readAllBytes(file.toPath()), StandardCharsets.UTF_8).trim() : ""; }
        catch (IOException error) { return ""; }
    }

    private static void write(File file, String text) {
        try { Files.write(file.toPath(), text.getBytes(StandardCharsets.UTF_8)); } catch (IOException ignored) { }
    }
}
