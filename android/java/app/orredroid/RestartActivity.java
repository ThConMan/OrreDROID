package app.orredroid;

import android.app.Activity;
import android.app.ActivityManager;
import android.content.Intent;
import android.os.Bundle;
import android.os.Process;

/**
 * Opens the app again from the start, in a process of its own: the launcher's Node runs inside the app's
 * main process and has no clean way to stop, so the app's other processes are ended and the launcher
 * started fresh (where a planned storage move is carried out before anything opens a file).
 */
public final class RestartActivity extends Activity {
    static void restart(Activity from) {
        from.startActivity(new Intent(from, RestartActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
    }

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        ActivityManager manager = getSystemService(ActivityManager.class);
        java.util.List<Integer> ended = new java.util.ArrayList<>();
        if (manager.getRunningAppProcesses() != null) {
            for (ActivityManager.RunningAppProcessInfo process : manager.getRunningAppProcesses()) {
                if (process.uid == Process.myUid() && process.pid != Process.myPid()) {
                    Process.killProcess(process.pid);
                    ended.add(process.pid);
                }
            }
        }
        // (gone before the launcher is asked for, so it isn't handed to a process on its way out)
        for (long until = System.currentTimeMillis() + 3000; System.currentTimeMillis() < until;) {
            boolean left = false;
            for (int pid : ended) left |= new java.io.File("/proc/" + pid).exists();
            if (!left) break;
            try { Thread.sleep(20); } catch (InterruptedException stop) { break; }
        }
        startActivity(new Intent(this, WebLauncherActivity.class)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
        finish();
        Runtime.getRuntime().exit(0);
    }
}
