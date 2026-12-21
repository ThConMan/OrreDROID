package app.orredroid;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.Environment;
import android.os.storage.StorageManager;
import android.os.storage.StorageVolume;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.ArrayList;
import java.util.List;

/**
 * Where the player's folder (discs, saves, the files they add) is kept: the phone's own storage or a card's
 * app folder (Android/data/app.orredroid/files on it, which needs no permission). The launcher's working
 * folder stays on the phone, as it holds links a card's file system cannot.
 *
 * A move copies every file first and checks it, and only then deletes the old ones. A failed copy changes nothing,
 * and a file already at the new place is never replaced: the old one is left where it was. A move that was cut off
 * (the app closed, the phone died) is finished the next time the app starts, as it is recorded until it is done.
 */
final class Storage {
    static final String FOLDER = "documents";
    private static final String PREFS = "storage", ROOT = "root", MOVE_FROM = "moveFrom", MOVE_TO = "moveTo", NOTE = "note";
    private static final String PART = ".orremove";
    private static final long ROOM_LEFT = 200L << 20;   // left free on the new place after a move

    interface Progress { void at(long done, long total); }

    static final class Place {
        final String id, name;
        final File root;
        Place(String id, String name, File root) { this.id = id; this.name = name; this.root = root; }
    }

    private final Context context;
    private final SharedPreferences prefs;

    Storage(Context context) {
        this.context = context;
        prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }

    File phone() { return context.getFilesDir(); }

    /** The chosen place's root; the phone's own if none was chosen. */
    File root() {
        String at = prefs.getString(ROOT, null);
        return at == null ? phone() : new File(at);
    }

    boolean onPhone() { return same(root(), phone()); }

    /** A card's root is usable only while the card is in. */
    static boolean usable(File root) {
        return root.isDirectory() && Environment.MEDIA_MOUNTED.equals(Environment.getExternalStorageState(root));
    }

    boolean rootUsable() { return onPhone() || usable(root()); }

    /** The phone, then each card that is in now. */
    List<Place> places() {
        List<Place> places = new ArrayList<>();
        places.add(new Place("phone", "Phone storage", phone()));
        StorageManager manager = context.getSystemService(StorageManager.class);
        File[] all = context.getExternalFilesDirs(null);
        for (int i = 1; i < all.length; ++i) {   // (the first is the phone's shared storage: the same chip)
            File dir = all[i];
            if (dir == null || !Environment.isExternalStorageRemovable(dir) || !usable(dir)) continue;
            StorageVolume volume = manager.getStorageVolume(dir);
            String uuid = volume != null && volume.getUuid() != null ? volume.getUuid() : "card" + i;
            String name = volume != null ? volume.getDescription(context) : "SD card";
            places.add(new Place(uuid, name, dir));
        }
        return places;
    }

    Place place(String id) {
        for (Place place : places()) if (place.id.equals(id)) return place;
        return null;
    }

    /** For the launcher: { id, name, folder, here } of each place. */
    String placesJson() {
        JSONArray list = new JSONArray();
        File now = root();
        try {
            for (Place place : places()) {
                list.put(new JSONObject().put("id", place.id).put("name", place.name)
                        .put("folder", new File(place.root, FOLDER).getPath()).put("here", same(place.root, now)));
            }
        } catch (JSONException impossible) { throw new IllegalStateException(impossible); }
        return list.toString();
    }

    void useHere(File root) { prefs.edit().putString(ROOT, root.getPath()).commit(); }

    void planMove(File to) {
        prefs.edit().putString(MOVE_FROM, root().getPath()).putString(MOVE_TO, to.getPath()).commit();
    }

    boolean movePlanned() { return prefs.contains(MOVE_TO); }

    String movingTo() {
        String to = prefs.getString(MOVE_TO, null);
        if (to == null) return null;
        for (Place place : places()) if (same(place.root, new File(to))) return place.name;
        return "the new place";
    }

    void cancelMove() { prefs.edit().remove(MOVE_FROM).remove(MOVE_TO).commit(); }

    /** What the last move left to say, once. */
    String takeNote() {
        String note = prefs.getString(NOTE, null);
        if (note != null) prefs.edit().remove(NOTE).commit();
        return note;
    }

    /**
     * Deletes what a cut-off move left: its part files, on every place that is there now. Only a move makes them, and one
     * is a file only once it is renamed, so none is anything but a copy that may be made again. (Left on a card, a part
     * of a disc would be picked up as a disc by the launcher's look through the folder.)
     */
    void clearParts() {
        for (Place place : places()) clearParts(new File(place.root, FOLDER));
    }

    private static void clearParts(File dir) {
        File[] children = dir.listFiles();
        if (children == null) return;
        for (File child : children) {
            if (Files.isSymbolicLink(child.toPath())) continue;
            if (child.isDirectory()) clearParts(child);
            else if (child.getName().endsWith(PART)) child.delete();
        }
    }

    /** Carries out the planned move. On failure nothing has changed and the move is no longer planned. */
    void move(Progress progress) throws IOException {
        File from = new File(prefs.getString(MOVE_FROM, root().getPath()), FOLDER);
        File toRoot = new File(prefs.getString(MOVE_TO, null));
        File to = new File(toRoot, FOLDER);
        if (!same(toRoot, phone()) && !usable(toRoot)) {
            cancelMove();
            throw new IOException("The card isn't in.");
        }
        List<String> files = new ArrayList<>(), dirs = new ArrayList<>();
        int[] skipped = {0};
        if (from.isDirectory()) walk(from, "", files, dirs, skipped);

        // What needs copying: what isn't there, or is there only as an earlier move's part
        List<String> copy = new ArrayList<>(), done = new ArrayList<>(), kept = new ArrayList<>();
        long total = 0;
        for (String name : files) {
            File source = new File(from, name), target = new File(to, name);
            if (!target.exists()) { copy.add(name); total += source.length(); }
            else if (sameContents(source, target)) done.add(name);
            else kept.add(name);
        }
        if (total > 0 && usableSpace(toRoot) < total + ROOM_LEFT) {
            cancelMove();
            throw new IOException("There isn't room. It needs " + gb(total + ROOM_LEFT) + ", and there's " + gb(usableSpace(toRoot)) + " free.");
        }

        // 1. copy each to a part file, and check it
        List<File> parts = new ArrayList<>();
        long copied = 0;
        try {
            for (String name : dirs) mkdirs(new File(to, name));
            byte[] buffer = new byte[1 << 20];
            for (String name : copy) {
                File source = new File(from, name), part = new File(to, name + PART);
                mkdirs(part.getParentFile());
                parts.add(part);
                try (InputStream in = new FileInputStream(source); FileOutputStream out = new FileOutputStream(part)) {
                    for (int read; (read = in.read(buffer)) > 0;) {
                        out.write(buffer, 0, read);
                        copied += read;
                        progress.at(copied, total);
                    }
                    out.getFD().sync();
                }
                if (part.length() != source.length()) throw new IOException("The copy of " + name + " came out the wrong size.");
                part.setLastModified(source.lastModified());
            }
            // 2. each part becomes its file
            for (String name : copy) {
                Files.move(new File(to, name + PART).toPath(), new File(to, name).toPath(), StandardCopyOption.ATOMIC_MOVE);
            }
        } catch (IOException error) {
            for (File part : parts) part.delete();
            cancelMove();
            throw error;
        }
        // 3. the new place is the place, and then the old files go (what was there already stays, both copies)
        prefs.edit().putString(ROOT, toRoot.getPath()).commit();
        for (String name : copy) new File(from, name).delete();
        for (String name : done) new File(from, name).delete();
        for (int i = dirs.size() - 1; i >= 0; --i) new File(from, dirs.get(i)).delete();   // (only empty ones go)
        from.delete();
        String note = null;
        int left = kept.size() + skipped[0];
        if (left > 0) {
            List<String> names = new ArrayList<>();
            for (String name : kept) if (names.size() < 3) names.add(name.substring(name.lastIndexOf('/') + 1));
            String which = names.isEmpty() ? "" : " (" + String.join(", ", names) + (left > names.size() ? ", ..." : "") + ")";
            note = left == 1
                    ? "1 file wasn't moved" + which + ": " + nameOf(toRoot) + " already had a different file with that name. Both are kept, and yours is still on " + nameOf(from.getParentFile()) + "."
                    : left + " files weren't moved" + which + ": " + nameOf(toRoot) + " already had different files with those names. Both copies are kept, and yours are still on " + nameOf(from.getParentFile()) + ".";
        }
        SharedPreferences.Editor edit = prefs.edit().remove(MOVE_FROM).remove(MOVE_TO);
        if (note != null) edit.putString(NOTE, note);
        edit.commit();
    }

    private static void walk(File dir, String at, List<String> files, List<String> dirs, int[] skipped) throws IOException {
        File[] children = dir.listFiles();
        if (children == null) throw new IOException("Couldn't read " + dir.getPath() + ".");
        for (File child : children) {
            String name = at.isEmpty() ? child.getName() : at + "/" + child.getName();
            if (Files.isSymbolicLink(child.toPath())) { skipped[0]++; continue; }   // (a card can't hold one; it stays)
            if (child.isDirectory()) { dirs.add(name); walk(child, name, files, dirs, skipped); }
            else if (child.isFile() && !child.getName().endsWith(PART)) files.add(name);
        }
    }

    private String nameOf(File root) {
        for (Place place : places()) if (same(place.root, root)) return place.name;
        return "the old place";
    }

    private static boolean sameContents(File a, File b) throws IOException {
        if (!b.isFile() || a.length() != b.length()) return false;
        byte[] x = new byte[1 << 20], y = new byte[1 << 20];
        try (InputStream one = new FileInputStream(a); InputStream two = new FileInputStream(b)) {
            for (int read; (read = one.read(x)) > 0;) {
                for (int got = 0; got < read;) {
                    int more = two.read(y, got, read - got);
                    if (more < 0) return false;
                    got += more;
                }
                for (int i = 0; i < read; ++i) if (x[i] != y[i]) return false;
            }
        }
        return true;
    }

    private static void mkdirs(File dir) throws IOException {
        if (!dir.isDirectory() && !dir.mkdirs()) throw new IOException("Couldn't make the folder " + dir.getPath() + ".");
    }

    private static long usableSpace(File root) { return root.getUsableSpace(); }

    static String gb(long bytes) { return String.format(java.util.Locale.US, "%.1f GB", bytes / 1e9); }

    static boolean same(File a, File b) {
        try { return a.getCanonicalPath().equals(b.getCanonicalPath()); }
        catch (IOException error) { return a.getAbsolutePath().equals(b.getAbsolutePath()); }
    }
}
