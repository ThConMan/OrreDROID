package app.orredroid;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

public final class LauncherActivity extends Activity {
    private enum Game {
        COLOSSEUM("Pokémon Colosseum", "GC6E01", ColosseumActivity.class),
        XD("Pokémon XD: Gale of Darkness", "GXXE01", XdActivity.class);

        final String title;
        final String discId;
        final Class<? extends GameActivity> activity;

        Game(String title, String discId, Class<? extends GameActivity> activity) {
            this.title = title;
            this.discId = discId;
            this.activity = activity;
        }
    }

    private static final ExecutorService IMPORTS = Executors.newSingleThreadExecutor();
    private static final int PICK_DISC = 100;
    private static final int SAVE_LOG = 101;
    private final Button[] play = new Button[Game.values().length];
    private final Button[] pick = new Button[Game.values().length];
    private final Button[] logs = new Button[Game.values().length];
    private TextView status;
    private Game selecting;
    private boolean importing;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (state != null && state.containsKey("selection")) {
            selecting = Game.valueOf(state.getString("selection"));
        }
        LinearLayout content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        int margin = dp(24);
        content.setPadding(margin, margin, margin, margin);
        TextView name = new TextView(this);
        name.setText("OrreDROID");
        name.setTextSize(32);
        content.addView(name);
        for (Game game : Game.values()) {
            TextView title = new TextView(this);
            title.setText(game.title);
            title.setTextSize(20);
            title.setPadding(0, dp(24), 0, dp(4));
            content.addView(title);
            play[game.ordinal()] = button(content, "Play", v -> startActivity(new Intent(this, game.activity)));
            pick[game.ordinal()] = button(content, "Choose US disc image", v -> choose(game));
            logs[game.ordinal()] = button(content, "Export game log", v -> exportLog(game));
        }
        status = new TextView(this);
        status.setPadding(0, dp(14), 0, 0);
        status.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        content.addView(status);
        ScrollView scroll = new ScrollView(this);
        scroll.addView(content);
        setContentView(scroll);
        refresh();
    }

    @Override protected void onResume() {
        super.onResume();
        if (status != null) refresh();
    }

    @Override protected void onSaveInstanceState(Bundle state) {
        if (selecting != null) state.putString("selection", selecting.name());
        super.onSaveInstanceState(state);
    }

    private Button button(LinearLayout parent, String label, View.OnClickListener action) {
        Button button = new Button(this);
        button.setText(label);
        button.setAllCaps(false);
        button.setOnClickListener(action);
        parent.addView(button);
        return button;
    }

    private int dp(int px) {
        return Math.round(getResources().getDisplayMetrics().density * px);
    }

    private File disc(Game game) {
        return new File(getFilesDir(), game.discId + ".iso");
    }

    private File log(Game game) {
        return new File(new File(getFilesDir(), game.discId), "game.log");
    }

    private void refresh() {
        for (Game game : Game.values()) {
            int i = game.ordinal();
            boolean ready = disc(game).isFile();
            play[i].setEnabled(ready && !importing);
            pick[i].setEnabled(!importing);
            pick[i].setText(ready ? "Replace disc image" : "Choose US disc image");
            logs[i].setVisibility(log(game).isFile() ? View.VISIBLE : View.GONE);
        }
    }

    private void choose(Game game) {
        selecting = game;
        Intent picker = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        picker.addCategory(Intent.CATEGORY_OPENABLE);
        picker.setType("*/*");
        startActivityForResult(picker, PICK_DISC);
    }

    private void exportLog(Game game) {
        selecting = game;
        Intent picker = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        picker.addCategory(Intent.CATEGORY_OPENABLE);
        picker.setType("text/plain");
        picker.putExtra(Intent.EXTRA_TITLE, "OrreDROID-" + game.discId + ".txt");
        startActivityForResult(picker, SAVE_LOG);
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != PICK_DISC && request != SAVE_LOG) return;
        Game game = selecting;
        selecting = null;
        if (game == null || result != RESULT_OK || data == null || data.getData() == null) return;
        if (request == SAVE_LOG) {
            try (java.io.OutputStream output = getContentResolver().openOutputStream(data.getData(), "wt")) {
                if (output == null) throw new IOException("The file could not be opened.");
                Files.copy(log(game).toPath(), output);
                status.setText("Game log exported.");
            } catch (IOException | SecurityException error) {
                status.setText("Could not export the game log. " + error.getMessage());
            }
            return;
        }
        importing = true;
        refresh();
        status.setText("Copying disc image…");
        Uri uri = data.getData();
        IMPORTS.execute(() -> {
            String message;
            try {
                importDisc(game, uri);
                message = game.title + " is ready to launch.";
            } catch (IOException | SecurityException error) {
                message = "Could not import the disc. " + error.getMessage();
            }
            String finished = message;
            runOnUiThread(() -> {
                if (isDestroyed()) return;
                importing = false;
                status.setText(finished);
                refresh();
            });
        });
    }

    private void importDisc(Game game, Uri uri) throws IOException {
        File staged = File.createTempFile(game.discId, ".partial", getFilesDir());
        try {
            long bytes;
            long fstEnd;
            try (InputStream input = getContentResolver().openInputStream(uri)) {
                if (input == null) throw new IOException("The file could not be opened.");
                byte[] header = new byte[0x440];
                int read = 0;
                while (read < header.length) {
                    int count = input.read(header, read, header.length - read);
                    if (count < 0) break;
                    read += count;
                }
                ByteBuffer info = ByteBuffer.wrap(header);
                if (read != header.length || !new String(header, 0, 6, StandardCharsets.US_ASCII).equals(game.discId)
                        || header[7] != 0 || info.getInt(0x1c) != 0xc2339f3d) {
                    throw new IOException("Choose the original US revision 0 ISO for " + game.title + ".");
                }
                long fstOffset = Integer.toUnsignedLong(info.getInt(0x424));
                long fstSize = Integer.toUnsignedLong(info.getInt(0x428));
                if (fstOffset < header.length || fstSize < 12 || fstSize > 16 * 1024 * 1024) {
                    throw new IOException("The disc's file table is invalid.");
                }
                fstEnd = fstOffset + fstSize;
                try (FileOutputStream output = new FileOutputStream(staged)) {
                    output.write(header);
                    bytes = header.length;
                    byte[] buffer = new byte[256 * 1024];
                    for (int count; (count = input.read(buffer)) != -1;) {
                        output.write(buffer, 0, count);
                        bytes += count;
                    }
                    output.getFD().sync();
                }
            }
            if (bytes < fstEnd) throw new IOException("The image is incomplete.");
            Files.move(staged.toPath(), disc(game).toPath(), StandardCopyOption.ATOMIC_MOVE,
                    StandardCopyOption.REPLACE_EXISTING);
        } finally {
            Files.deleteIfExists(staged.toPath());
        }
    }
}
