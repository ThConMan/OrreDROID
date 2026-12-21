package app.orredroid;

import android.app.Activity;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageInfo;
import android.content.pm.PackageInstaller;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.provider.Settings;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;

/* A new OrreDROID from its GitHub releases: downloaded here, then handed to Android's installer, which asks the
 * player to confirm. Only an APK from this app's own releases, with this app's name, is installed; Android itself
 * refuses one that isn't signed as this one is. Saves are in the app's data, which an update keeps. */
final class Updater {
    interface Events { void say(String state, int percent, String message); }

    private static final String FROM = "https://github.com/ThConMan/OrreDROID/releases/download/";
    private static final String DONE = "app.orredroid.INSTALLED";
    private final Activity activity;
    private final Events events;
    private File waiting;          // downloaded, for when the player has allowed installs from OrreDROID
    private boolean busy;

    Updater(Activity activity, Events events) {
        this.activity = activity;
        this.events = events;
        IntentFilter filter = new IntentFilter(DONE);
        activity.registerReceiver(new BroadcastReceiver() {
            @Override public void onReceive(Context context, Intent intent) { result(intent); }
        }, filter, Context.RECEIVER_NOT_EXPORTED);
    }

    void start(String url) {
        if (busy) return;
        if (url == null || !url.startsWith(FROM) || !url.endsWith(".apk")) {
            events.say("failed", 0, "That isn't an OrreDROID release.");
            return;
        }
        busy = true;
        new Thread(() -> {
            File apk = new File(activity.getCacheDir(), "OrreDROID-update.apk");
            try {
                download(url, apk);
                PackageManager packages = activity.getPackageManager();
                PackageInfo got = packages.getPackageArchiveInfo(apk.getPath(), 0);
                if (got == null || !activity.getPackageName().equals(got.packageName))
                    throw new IOException("The download isn't OrreDROID.");
                activity.runOnUiThread(() -> install(apk));
            } catch (IOException | RuntimeException error) {
                apk.delete();
                busy = false;
                events.say("failed", 0, "The download didn't finish. " + error.getMessage());
            }
        }, "OrreDROID update").start();
    }

    /* back in OrreDROID from Android's "Install unknown apps" setting */
    void resumed() {
        if (waiting == null) return;
        File apk = waiting;
        waiting = null;
        if (activity.getPackageManager().canRequestPackageInstalls()) install(apk);
        else {
            busy = false;
            events.say("failed", 0, "OrreDROID isn't allowed to install updates yet. Tap Update again and turn on Allow from this source.");
        }
    }

    private void download(String url, File to) throws IOException {
        HttpURLConnection connection = (HttpURLConnection) new URL(url).openConnection();
        connection.setInstanceFollowRedirects(true);
        connection.setConnectTimeout(20000);
        connection.setReadTimeout(30000);
        connection.setRequestProperty("User-Agent", "OrreDROID");
        try {
            int code = connection.getResponseCode();
            if (code != 200) throw new IOException("GitHub answered " + code + ".");
            long size = connection.getContentLengthLong(), have = 0;
            int shown = -1;
            try (InputStream in = connection.getInputStream(); OutputStream out = new FileOutputStream(to)) {
                byte[] buffer = new byte[256 * 1024];
                for (int count; (count = in.read(buffer)) != -1;) {
                    out.write(buffer, 0, count);
                    have += count;
                    int percent = size > 0 ? (int) (have * 100 / size) : 0;
                    if (percent != shown) { shown = percent; events.say("downloading", percent, null); }
                }
            }
            if (size > 0 && have != size) throw new IOException("It stopped part way.");
        } finally {
            connection.disconnect();
        }
    }

    private void install(File apk) {
        if (!activity.getPackageManager().canRequestPackageInstalls()) {
            // Android asks once: allow OrreDROID to install apps. The install goes on when the player comes back
            waiting = apk;
            events.say("allow", 100, null);
            try {
                activity.startActivity(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:" + activity.getPackageName())));
            } catch (android.content.ActivityNotFoundException error) {
                waiting = null;
                busy = false;
                events.say("failed", 0, "Android's setting for this couldn't be opened.");
            }
            return;
        }
        events.say("installing", 100, null);
        new Thread(() -> {
            try {
                PackageInstaller installer = activity.getPackageManager().getPackageInstaller();
                PackageInstaller.SessionParams params = new PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL);
                params.setAppPackageName(activity.getPackageName());
                params.setSize(apk.length());
                int id = installer.createSession(params);
                try (PackageInstaller.Session session = installer.openSession(id)) {
                    try (InputStream in = new FileInputStream(apk); OutputStream out = session.openWrite("OrreDROID.apk", 0, apk.length())) {
                        byte[] buffer = new byte[256 * 1024];
                        for (int count; (count = in.read(buffer)) != -1;) out.write(buffer, 0, count);
                        session.fsync(out);
                    }
                    Intent done = new Intent(DONE).setPackage(activity.getPackageName());
                    PendingIntent result = PendingIntent.getBroadcast(activity, id, done, PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_MUTABLE);
                    session.commit(result.getIntentSender());
                }
            } catch (IOException | RuntimeException error) {
                busy = false;
                events.say("failed", 0, "Android couldn't start the install. " + error.getMessage());
            } finally {
                apk.delete();   // (the session has its own copy)
            }
        }, "OrreDROID install").start();
    }

    private void result(Intent intent) {
        int status = intent.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE);
        if (status == PackageInstaller.STATUS_PENDING_USER_ACTION) {
            Intent confirm = intent.getParcelableExtra(Intent.EXTRA_INTENT, Intent.class);
            if (confirm != null) {
                events.say("confirm", 100, null);
                activity.startActivity(confirm.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
            }
            return;
        }
        busy = false;
        if (status == PackageInstaller.STATUS_SUCCESS) events.say("installed", 100, null);
        else if (status == PackageInstaller.STATUS_FAILURE_ABORTED) events.say("cancelled", 0, null);
        else {
            String why = intent.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE);
            events.say("failed", 0, "Android didn't install it." + (why == null ? "" : " " + why));
        }
    }
}
