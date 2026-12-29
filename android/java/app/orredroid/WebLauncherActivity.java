package app.orredroid;

import android.app.Activity;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.view.WindowManager;
import android.webkit.ValueCallback;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceRequest;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.util.Iterator;
import java.util.LinkedHashMap;
import java.util.UUID;
import java.util.function.Consumer;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

public final class WebLauncherActivity extends Activity {
    static final String DISC = "disc";
    static final String ENV = "gameEnvironment";
    static final String WORK = "gameDocuments";
    static final String ORIENTATION = "orientation";
    private static final int FILE = 210;
    private static final int GAME = 211;
    private static final int EXPORT = 212;
    private static final int DRIVER = 213;
    private WebView web;
    private TextView note;
    private Uri origin;
    private ValueCallback<Uri[]> picker;
    private Storage storage;
    private Updater updater;

    // Android can close this window and open it again with the app still running (a change of text size or theme, memory
    // running short during a game). Node can't start twice in a process (V8 aborts), so the launcher's program and what it
    // is doing belong to the process, and a new window joins them.
    private static final Handler MAIN = new Handler(Looper.getMainLooper());
    private static WebLauncherActivity current;
    private static boolean started;
    private static String failure;
    private static Uri page;
    private static volatile FileOutputStream channel;
    private static volatile File documents;
    private static volatile String moveNote;
    private static int orientation = ActivityInfo.SCREEN_ORIENTATION_FULL_SENSOR;
    private static boolean awake;
    private static File gameStatus;
    private static File exporting;
    private static boolean reporting;
    private static boolean playing;

    private static native int runLauncher(String script, int fd, String[] keys, String[] values);

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        storage = new Storage(this);
        updater = new Updater(this, this::sendUpdate);
        note = new TextView(this);
        note.setPadding(32, 32, 32, 32);
        note.setText("Opening OrreDROID…");
        current = this;
        // (a new window over a game gets its result; one opened from the start has no game under it any more)
        if (playing && state == null) gameEnded();
        setRequestedOrientation(orientation);
        keepAwake();
        if (failure != null) showFailure(failure);
        else if (page != null) openPage(page);
        else start();
    }

    @Override protected void onDestroy() {
        if (current == this) current = null;
        if (web != null) web.destroy();
        super.onDestroy();
    }

    private void start() {
        note.setText("Opening OrreDROID…");
        setContentView(note);
        if (started) return;
        started = true;
        new Thread(this::boot, "OrreDROID launcher").start();
    }

    /** On the main thread, with the window there is by then. */
    private static void onScreen(Consumer<WebLauncherActivity> act) {
        MAIN.post(() -> { if (current != null) act.accept(current); });
    }

    private void keepAwake() {
        if (awake) getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        else getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    }

    @Override protected void onResume() {
        super.onResume();
        if (updater != null) updater.resumed();
    }

    /* how a new OrreDROID's download and install are going, for the launcher's page */
    private void sendUpdate(String state, int percent, String message) {
        JSONObject event = new JSONObject();
        try {
            event.put("event", "update").put("state", state).put("percent", percent);
            if (message != null) event.put("message", message);
        } catch (org.json.JSONException ignored) { }
        send(event.toString());
    }

    private void send(String line) {
        FileOutputStream out = channel;
        if (out == null) return;
        synchronized (out) {
            try { out.write((line + "\n").getBytes(StandardCharsets.UTF_8)); }
            catch (IOException ignored) { /* the launcher is gone */ }
        }
    }

    private static void say(String text) {
        onScreen(window -> window.note.setText(text));
    }

    /** A planned move, then the player's folder where it is now; false if its card isn't in. */
    private boolean place() {
        storage.clearParts();
        if (storage.movePlanned()) {
            String where = storage.movingTo();
            int[] shown = {-1};
            say("Moving your games to " + where + "…");
            try {
                storage.move((done, total) -> {
                    int percent = total > 0 ? (int) (done * 100 / total) : 100;
                    if (percent != shown[0]) { shown[0] = percent; say("Moving your games to " + where + "… " + percent + "%"); }
                });
                String left = storage.takeNote();
                moveNote = "Your games are on " + where + " now." + (left != null ? "\n\n" + left : "");
            } catch (IOException error) {
                moveNote = "Nothing was moved. " + error.getMessage();
            }
        }
        if (!storage.rootUsable()) return false;
        File folder = new File(storage.root(), Storage.FOLDER);
        folder.mkdirs();
        try { documents = folder.getCanonicalFile(); } catch (IOException error) { documents = folder; }
        return documents.isDirectory();
    }

    private void showCardMissing() {
        started = false;
        LinearLayout panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setPadding(48, 96, 48, 48);
        TextView text = new TextView(this);
        text.setTextSize(18);
        text.setText("Your games are on your SD card, and the card isn't in.\n\nPut it back, then tap Try again.");
        panel.addView(text);
        Button again = new Button(this);
        again.setText("Try again");
        again.setOnClickListener(v -> start());
        panel.addView(again);
        Button phone = new Button(this);
        phone.setText("Use phone storage instead");
        phone.setOnClickListener(v -> new android.app.AlertDialog.Builder(this)
                .setTitle("Start over on the phone?")
                .setMessage("Your games and saves stay on the card. You can move back to it from Storage when it's in, and nothing on either is replaced.")
                .setNegativeButton("Cancel", null)
                .setPositiveButton("Use phone storage", (d, w) -> {
                    storage.useHere(storage.phone());
                    start();
                }).show());
        panel.addView(phone);
        setContentView(panel);
    }

    private void boot() {
        try {
            if (!place()) {
                onScreen(WebLauncherActivity::showCardMissing);
                return;
            }
            System.loadLibrary("orre_launcher");
            long version = getPackageManager().getPackageInfo(getPackageName(), 0).lastUpdateTime;
            // The real names of the folders (/data/data/..., not /data/user/0/...): Node names each file it loads by its
            // real path, and the launcher's hooks (autosaves.js, unlimited.js, kept.js) match the files by name
            File assets = new File(getCodeCacheDir(), "launcher-" + version).getCanonicalFile();
            unpackLauncher(assets.toPath());
            // some systems start an app with its standard error closed: the pipe would take its number, and the launcher's
            // log then closes that
            for (int number = 0; number <= 2; ) {
                ParcelFileDescriptor none = ParcelFileDescriptor.open(new File("/dev/null"), ParcelFileDescriptor.MODE_READ_WRITE);
                number = none.getFd();
                if (number <= 2) none.detachFd(); else none.close();
            }
            ParcelFileDescriptor[] pipe = ParcelFileDescriptor.createSocketPair();
            channel = new ParcelFileDescriptor.AutoCloseOutputStream(pipe[0].dup());
            new Thread(() -> receive(pipe[0]), "OrreDROID launcher messages").start();
            LinkedHashMap<String, String> env = new LinkedHashMap<>();
            env.put("ORRE_ANDROID", "1");
            env.put("ORRE_APP_VERSION", getPackageManager().getPackageInfo(getPackageName(), 0).versionName);
            env.put("ORRE_LAUNCHER", new File(assets, "launcher").getPath());
            env.put("ORRE_GAMES", new File(assets, "games").getPath());
            env.put("ORRE_BINARIES", getApplicationInfo().nativeLibraryDir);
            env.put("ORRE_FILES", documents.getPath());
            env.put("ORRE_PLACES", storage.placesJson());
            if (Driver.offered(this)) {
                Driver.folder(this).mkdirs();
                Driver.settle(this);
                env.put("ORRE_DRIVER", Driver.folder(this).getPath());
                env.put("ORRE_MAKER", android.os.Build.MANUFACTURER);
                env.put("ORRE_DRIVER_USUAL", Driver.usual() ? "turnip" : "own");
            }
            File data = new File(getFilesDir(), "launcher-state");
            data.mkdirs();
            data = data.getCanonicalFile();
            env.put("ORRE_DATA", data.getPath());
            env.put("ORRE_TOKEN", UUID.randomUUID().toString().replace("-", ""));
            env.put("HOME", documents.getPath());
            int code = runLauncher(new File(assets, "phone/bootstrap.cjs").getPath(), pipe[1].detachFd(),
                    env.keySet().toArray(new String[0]), env.values().toArray(new String[0]));
            fail("The launcher stopped (" + code + ").");
        } catch (Exception | UnsatisfiedLinkError error) {
            fail("The shared launcher could not start. " + error.getMessage());
        }
    }

    private void unpackLauncher(Path folder) throws IOException {
        Path ready = folder.resolve(".ready");
        if (Files.isRegularFile(ready)) return;
        Files.createDirectories(folder);
        try (ZipInputStream zip = new ZipInputStream(getAssets().open("orre-launcher.zip"))) {
            for (ZipEntry entry; (entry = zip.getNextEntry()) != null;) {
                Path output = folder.resolve(entry.getName()).normalize();
                if (!output.startsWith(folder)) throw new IOException("Invalid launcher asset path.");
                if (entry.isDirectory()) Files.createDirectories(output);
                else {
                    Files.createDirectories(output.getParent());
                    Files.copy(zip, output, StandardCopyOption.REPLACE_EXISTING);
                }
            }
        }
        Files.createFile(ready);
    }

    private static void receive(ParcelFileDescriptor fd) {
        try (BufferedReader reader = new BufferedReader(new InputStreamReader(
                new ParcelFileDescriptor.AutoCloseInputStream(fd), StandardCharsets.UTF_8))) {
            for (String line; (line = reader.readLine()) != null;) {
                JSONObject message = new JSONObject(line);
                MAIN.post(() -> {
                    if (message.has("ready")) page = Uri.parse(message.optString("ready"));
                    if (message.has("awake")) awake = message.optBoolean("awake");
                    if (current != null) current.heard(message);
                });
            }
        } catch (IOException | JSONException error) {
            fail("Lost the connection to the launcher. " + error.getMessage());
        }
    }

    private static void fail(String message) {
        MAIN.post(() -> {
            failure = message;
            if (current != null) current.showFailure(message);
        });
    }

    private void showFailure(String message) {
        LinearLayout panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        TextView text = new TextView(this);
        text.setText(message);
        panel.addView(text);
        Button fallback = new Button(this);
        fallback.setText("Open basic launcher");
        fallback.setOnClickListener(v -> startActivity(new Intent(this, LauncherActivity.class)));
        panel.addView(fallback);
        setContentView(panel);
    }

    private boolean sameOrigin(Uri uri) {
        return origin != null && "http".equals(uri.getScheme()) &&
                origin.getHost().equals(uri.getHost()) && origin.getPort() == uri.getPort();
    }

    private void openPage(Uri url) {
        if (!"http".equals(url.getScheme()) || !"127.0.0.1".equals(url.getHost()) || url.getPort() < 1) return;
        if (web != null && sameOrigin(url)) return;
        origin = url;
        if (web != null) web.destroy();
        web = new WebView(this);
        web.getSettings().setJavaScriptEnabled(true);
        web.getSettings().setDomStorageEnabled(true);
        web.getSettings().setAllowFileAccess(false);
        web.getSettings().setUseWideViewPort(true);   // the page's viewport line counts (Text and UI size)
        web.setWebViewClient(new WebViewClient() {
            @Override public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
                return !sameOrigin(request.getUrl());
            }
        });
        web.setWebChromeClient(new WebChromeClient() {
            @Override public boolean onShowFileChooser(WebView view, ValueCallback<Uri[]> callback,
                                                        FileChooserParams params) {
                if (picker != null) return false;
                picker = callback;
                try {
                    startActivityForResult(params.createIntent(), FILE);
                } catch (android.content.ActivityNotFoundException error) {
                    picker = null;
                    callback.onReceiveValue(null);
                }
                return true;
            }
        });
        setContentView(web);
        web.loadUrl(url.toString());
        String told = moveNote;
        moveNote = null;
        if (told != null) new android.app.AlertDialog.Builder(this).setTitle("Storage").setMessage(told).setPositiveButton("OK", null).show();
    }

    private void heard(JSONObject message) {
        if (message.has("failed")) fail(message.optString("failed"));
        if (message.has("ready")) openPage(page);
        if (message.has("awake")) keepAwake();
        if (message.has("screen")) {
            switch (message.optString("screen")) {
                case "upright": orientation = ActivityInfo.SCREEN_ORIENTATION_PORTRAIT; break;
                case "sideways": orientation = ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE; break;
                default: orientation = ActivityInfo.SCREEN_ORIENTATION_FULL_SENSOR;
            }
            setRequestedOrientation(orientation);
        }
        if (message.has("copy")) {
            ClipboardManager clipboard = getSystemService(ClipboardManager.class);
            clipboard.setPrimaryClip(ClipData.newPlainText("OrreDROID", message.optString("copy")));
        }
        if (message.has("url")) {
            Uri url = Uri.parse(message.optString("url"));
            String scheme = url.getScheme();
            if ("https".equals(scheme) || "http".equals(scheme) || "mailto".equals(scheme)) {
                try { startActivity(new Intent(Intent.ACTION_VIEW, url)); }
                catch (android.content.ActivityNotFoundException ignored) { }
            }
        }
        if (message.has("files")) chooseExport(new File(message.optString("files")));
        if (message.has("play")) play(message.optString("play"), message.optJSONObject("env"));
        if (message.has("storage")) moveTo(message.optString("storage"));
        if (message.has("report")) chooseReport();
        if (message.has("gather")) gatherReport();
        if (message.has("driver") && !playing) chooseDriver();
        if (message.has("driverFile") && !playing) addDriver(Uri.fromFile(new File(message.optString("driverFile"))));
        if (message.has("install") && !playing) updater.start(message.optString("install"));
    }

    private void play(String id, JSONObject env) {
        if (playing) return;
        boolean xd = "xd".equals(id);
        if (env == null || (!xd && !"colosseum".equals(id))) return;
        File disc = new File(env.optString("COLO_DISC"));
        if (!disc.isFile()) {
            sendEnded(1);
            return;
        }
        Bundle options = new Bundle();
        for (Iterator<String> keys = env.keys(); keys.hasNext();) {
            String key = keys.next();
            if (key.matches("(COLO|SMS)_[A-Z0-9_]+")) options.putString(key, env.optString(key));
        }
        gameStatus = new File(documents, xd ? ".xd-exit" : ".colosseum-exit");
        gameStatus.delete();
        playing = true;
        Intent launch = new Intent(this, xd ? XdActivity.class : ColosseumActivity.class);
        launch.putExtra(DISC, disc.getPath());
        launch.putExtra(ENV, options);
        launch.putExtra(WORK, documents.getPath());
        launch.putExtra(ORIENTATION, orientation);
        startActivityForResult(launch, GAME);
    }

    private void moveTo(String id) {
        Storage.Place place = storage.place(id);
        if (place == null || playing || Storage.same(place.root, storage.root())) return;
        storage.planMove(place.root);
        RestartActivity.restart(this);
    }

    private void gameEnded() {
        playing = false;
        if (Driver.offered(this)) Driver.settle(this);
        sendEnded(gameStatus != null && gameStatus.isFile() ? 0 : 1);
    }

    private void sendEnded(int code) {
        // Android may have ended the launcher while the game was in front: a new one, with no game to end, may not be
        // listening yet
        send("{\"event\":\"ended\",\"code\":" + code + "}");
    }

    /* a driver zip the player downloaded (DriverPackage.java) */
    private void chooseDriver() {
        Intent open = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        open.addCategory(Intent.CATEGORY_OPENABLE);
        open.setType("*/*");   // (some file apps don't know a zip's type)
        try { startActivityForResult(open, DRIVER); }
        catch (android.content.ActivityNotFoundException error) { sendDriver(null, "Could not open Android's file picker."); }
    }

    private void addDriver(Uri from) {
        new Thread(() -> {
            try { sendDriver(DriverPackage.add(this, from), null); }
            catch (DriverPackage.Refused refused) { sendDriver(null, refused.getMessage()); }
            catch (IOException | RuntimeException error) { sendDriver(null, "The driver could not be added. " + error.getMessage()); }
        }, "OrreDROID driver").start();
    }

    private void sendDriver(String added, String failed) {
        try { send(new JSONObject().put("event", "driver").put("added", added).put("failed", failed).toString()); }
        catch (JSONException ignored) { }
    }

    /* a problem report for the launcher to send (ios/launcher/problem.js) */
    private void gatherReport() {
        File where = documents, file = new File(getCacheDir(), "problem-report.txt");
        new Thread(() -> {
            JSONObject answer = new JSONObject();
            try {
                answer.put("event", "reported");
                try (java.io.OutputStream output = new FileOutputStream(file)) {
                    Report.write(this, where, output);
                    answer.put("file", file.getPath());
                } catch (IOException | RuntimeException error) {
                    answer.put("failed", "The report could not be made. " + error.getMessage());
                }
            } catch (JSONException ignored) { }
            send(answer.toString());
        }, "OrreDROID report").start();
    }

    /* a problem report (Report.java), to wherever the player saves it */
    private void chooseReport() {
        try {
            reporting = true;
            Intent save = new Intent(Intent.ACTION_CREATE_DOCUMENT);
            save.addCategory(Intent.CATEGORY_OPENABLE);
            save.setType("text/plain");
            save.putExtra(Intent.EXTRA_TITLE, Report.fileName());
            startActivityForResult(save, EXPORT);
        } catch (android.content.ActivityNotFoundException error) {
            reporting = false;
            android.widget.Toast.makeText(this, "Could not open Android's export picker.", android.widget.Toast.LENGTH_LONG).show();
        }
    }

    private void chooseExport(File file) {
        try {
            if (!file.isFile() || !file.getCanonicalFile().toPath().startsWith(documents.getCanonicalFile().toPath())) return;
            exporting = file;
            Intent save = new Intent(Intent.ACTION_CREATE_DOCUMENT);
            save.addCategory(Intent.CATEGORY_OPENABLE);
            save.setType("application/octet-stream");
            save.putExtra(Intent.EXTRA_TITLE, file.getName());
            startActivityForResult(save, EXPORT);
        } catch (IOException | android.content.ActivityNotFoundException error) {
            android.widget.Toast.makeText(this, "Could not open Android's export picker.", android.widget.Toast.LENGTH_LONG).show();
        }
    }

    @Override protected void onActivityResult(int request, int code, Intent data) {
        super.onActivityResult(request, code, data);
        if (request == FILE && picker != null) {
            ValueCallback<Uri[]> callback = picker;
            picker = null;
            Uri[] files = WebChromeClient.FileChooserParams.parseResult(code, data);
            if (code == RESULT_OK && data != null && data.getClipData() != null) {
                ClipData clip = data.getClipData();
                files = new Uri[clip.getItemCount()];
                for (int i = 0; i < files.length; ++i) files[i] = clip.getItemAt(i).getUri();
            }
            callback.onReceiveValue(files);
        } else if (request == DRIVER) {
            if (code == RESULT_OK && data != null && data.getData() != null) addDriver(data.getData());
        } else if (request == GAME) {
            gameEnded();
        } else if (request == EXPORT && reporting) {
            reporting = false;
            if (code == RESULT_OK && data != null && data.getData() != null) {
                File where = documents;
                new Thread(() -> {
                    String said = "Report saved. Send that file with your problem.";
                    try (java.io.OutputStream output = getContentResolver().openOutputStream(data.getData(), "wt")) {
                        if (output == null) throw new IOException("The file could not be opened.");
                        Report.write(this, where, output);
                    } catch (IOException | RuntimeException error) {
                        said = "Could not save the report. " + error.getMessage();
                    }
                    String shown = said;
                    runOnUiThread(() -> android.widget.Toast.makeText(this, shown, android.widget.Toast.LENGTH_LONG).show());
                }, "OrreDROID report").start();
            }
        } else if (request == EXPORT) {
            File file = exporting;
            exporting = null;
            if (code == RESULT_OK && data != null && data.getData() != null && file != null) {
                new Thread(() -> {
                    String said = "Saved " + file.getName() + ".";
                    try (java.io.OutputStream output = getContentResolver().openOutputStream(data.getData(), "wt")) {
                        if (output == null) throw new IOException("The file could not be opened.");
                        Files.copy(file.toPath(), output);
                    } catch (IOException | RuntimeException error) {
                        said = "Could not save " + file.getName() + ". " + error.getMessage();
                    }
                    String shown = said;
                    runOnUiThread(() -> android.widget.Toast.makeText(this, shown, android.widget.Toast.LENGTH_LONG).show());
                }, "OrreDROID export").start();
            }
        }
    }

    @Override public void onBackPressed() {
        moveTaskToBack(true);
    }
}
