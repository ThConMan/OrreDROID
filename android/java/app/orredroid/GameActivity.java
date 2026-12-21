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
        Bundle options = getIntent().getBundleExtra(WebLauncherActivity.ENV);
        if (options != null) {
            for (String key : options.keySet()) {
                args.add(key);
                args.add(options.getString(key));
            }
        }
        return args.toArray(new String[0]);
    }
}
