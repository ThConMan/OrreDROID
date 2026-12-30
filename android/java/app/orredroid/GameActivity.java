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

    /* SDL's pop-ups (the pause one: host/android.c) in the game menus' colours. Back does what the escape button does */
    @Override protected void messageboxCreateAndShow(Bundle args) {
        String[] words = args.getStringArray("buttonTexts");
        int[] ids = args.getIntArray("buttonIds"), flags = args.getIntArray("buttonFlags");
        android.widget.Button[] buttons = new android.widget.Button[words.length];
        android.app.Dialog[] shown = new android.app.Dialog[1];
        android.widget.Button first = null, escape = null;
        for (int i = 0; i < words.length; i++) {
            int id = ids[i];
            boolean main = (flags[i] & 1) != 0 || words.length == 1;
            android.widget.Button button = Look.button(this, words[i], main, v -> {
                messageboxSelection[0] = id;
                shown[0].dismiss();
            });
            buttons[words.length - 1 - i] = button;
            if (main) first = button;
            if ((flags[i] & 2) != 0 || words.length == 1) escape = button;
        }
        shown[0] = Look.popup(this, args.getString("title"), args.getString("message"), buttons);
        android.widget.Button back = escape;
        shown[0].setCanceledOnTouchOutside(false);
        shown[0].setCancelable(back != null);
        shown[0].setOnCancelListener(d -> messageboxSelection[0] = back == null ? -1 : ids[words.length - 1 - java.util.Arrays.asList(buttons).indexOf(back)]);
        shown[0].setOnDismissListener(d -> {
            synchronized (messageboxSelection) { messageboxSelection.notify(); }
        });
        // A controller: A presses the button it is on, or the main one before it has moved, and B is Back. Only a press begun here
        // counts, not the end of the one that opened this
        android.widget.Button main = first;
        shown[0].setOnKeyListener((d, key, event) -> {
            boolean a = key == android.view.KeyEvent.KEYCODE_BUTTON_A, b = key == android.view.KeyEvent.KEYCODE_BUTTON_B;
            if (!a && !b) return false;
            if (event.getAction() == android.view.KeyEvent.ACTION_DOWN && event.getRepeatCount() == 0) {
                android.view.View on = shown[0].getCurrentFocus();
                if (b) { if (back != null) shown[0].cancel(); }
                else if (on instanceof android.widget.Button) on.performClick();
                else if (main != null) main.performClick();
            }
            return true;
        });
        shown[0].show();
        if (first != null) first.requestFocus();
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
