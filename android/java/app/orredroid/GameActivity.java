package app.orredroid;

import android.view.HapticFeedbackConstants;
import android.os.Bundle;

import java.io.File;
import java.util.ArrayList;
import java.util.Collections;
import org.libsdl.app.SDLActivity;

public abstract class GameActivity extends SDLActivity {
    abstract String discId();
    abstract String library();

    public final void touchHaptic() {
        runOnUiThread(() -> getWindow().getDecorView().performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK));
    }

    @Override protected void onCreate(Bundle state) {
        if (getIntent().hasExtra(WebLauncherActivity.ORIENTATION)) {
            setRequestedOrientation(getIntent().getIntExtra(WebLauncherActivity.ORIENTATION, getRequestedOrientation()));
        }
        super.onCreate(state);
        // The game has all of the screen, the camera's edge too; upright, the picture starts below the camera (host/touch.c)
        android.view.WindowManager.LayoutParams look = getWindow().getAttributes();
        look.layoutInDisplayCutoutMode = android.view.WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        getWindow().setAttributes(look);
        getWindow().getDecorView().setOnApplyWindowInsetsListener((view, insets) -> {
            android.view.DisplayCutout camera = insets.getDisplayCutout();
            try {
                cutout(camera == null ? 0 : camera.getSafeInsetTop(), camera == null ? 0 : camera.getSafeInsetBottom());
            } catch (UnsatisfiedLinkError ignored) { }   // the game's library did not load: SDL says so
            return view.onApplyWindowInsets(insets);
        });
    }

    static native void cutout(int top, int bottom);
    static native void background(boolean on);

    /* SDL holds the game still while it isn't on screen */
    @Override protected void onPause() {
        tellBackground(true);
        super.onPause();
    }

    @Override protected void onResume() {
        super.onResume();
        tellBackground(false);
    }

    private static void tellBackground(boolean on) {
        try { background(on); } catch (UnsatisfiedLinkError ignored) { }   // (as above)
    }

    @Override protected String[] getLibraries() {
        return new String[]{"SDL2", library()};
    }

    @Override protected String[] getArguments() {
        File settings = new File(getFilesDir(), discId());
        settings.mkdirs();
        String disc = getIntent().getStringExtra(WebLauncherActivity.DISC);
        String work = getIntent().getStringExtra(WebLauncherActivity.WORK);
        ArrayList<String> args = new ArrayList<>();
        Collections.addAll(args, disc != null ? disc : new File(getFilesDir(), discId() + ".iso").getPath(),
                work != null ? work : settings.getPath(), getCacheDir().getPath(), settings.getPath());
        Collections.addAll(args, Driver.settings(this));
        Bundle options = getIntent().getBundleExtra(WebLauncherActivity.ENV);
        if (options != null) {
            for (String key : options.keySet()) {
                args.add(key);
                args.add(options.getString(key));
            }
        }
        // Test aid: am start ... --es COLO_INPUT ... sets the game's options (adb only: this activity isn't exported)
        for (String key : getIntent().getExtras() == null ? Collections.<String>emptySet() : getIntent().getExtras().keySet()) {
            if (!key.startsWith("COLO_") && !key.startsWith("SMS_")) continue;
            args.add(key);
            args.add(getIntent().getStringExtra(key));
        }
        return args.toArray(new String[0]);
    }
}
