package app.orredroid;

import android.content.Context;
import android.net.Uri;
import android.os.Build;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Enumeration;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipException;
import java.util.zip.ZipFile;

/* A graphics driver the player adds, from the zip emulators use for them (libadrenotools' "ADPKG"): meta.json, which names
 * the driver's library, and that library with any it needs beside it. Kept in driver/added/<id>/, meta.json with it */
final class DriverPackage {
    private DriverPackage() { }

    private static final long MOST = 200L << 20;   // (a driver is 10 to 60 MB)

    static File folder(Context context) { return new File(Driver.folder(context), "added"); }

    static final class Refused extends IOException {
        Refused(String why) { super(why); }
    }

    /* the driver's name; what is thrown is said to the player */
    static String add(Context context, Uri from) throws IOException {
        File zip = new File(context.getCacheDir(), "driver.zip"), parts = new File(Driver.folder(context), "adding");
        clear(parts);
        try {
            String hash = copy(context, from, zip);
            JSONObject about;
            String name;
            try (ZipFile file = new ZipFile(zip)) {
                ZipEntry meta = null;
                for (Enumeration<? extends ZipEntry> all = file.entries(); all.hasMoreElements();) {
                    ZipEntry each = all.nextElement();
                    if (last(each.getName()).equals("meta.json") && (meta == null || each.getName().length() < meta.getName().length())) meta = each;
                }
                if (meta == null) throw new Refused("That zip isn't a graphics driver. Pick a Turnip driver zip as you downloaded it, without unpacking it.");
                String inside = meta.getName().substring(0, meta.getName().length() - "meta.json".length());
                try {
                    about = new JSONObject(new String(bytes(file, meta, 1 << 16), StandardCharsets.UTF_8));
                } catch (JSONException error) {
                    throw new Refused("That driver's description can't be read.");
                }
                String library = about.optString("libraryName");
                if (!library.matches("[A-Za-z0-9._+-]+\\.so")) throw new Refused("That zip doesn't say which file is the driver.");
                int android = about.optInt("minApi", 0);
                if (android > Build.VERSION.SDK_INT) throw new Refused("That driver needs a newer version of Android.");
                if (!parts.mkdirs()) throw new IOException("There is no room to keep it.");
                long total = 0;
                for (Enumeration<? extends ZipEntry> all = file.entries(); all.hasMoreElements();) {
                    ZipEntry each = all.nextElement();
                    String path = each.getName();
                    if (each.isDirectory() || !path.startsWith(inside)) continue;
                    String plain = path.substring(inside.length());
                    if (!plain.matches("[A-Za-z0-9._+-]+\\.so")) continue;   // (only what lies beside meta.json, by a plain name)
                    File out = new File(parts, plain);
                    try (InputStream in = file.getInputStream(each); OutputStream to = new FileOutputStream(out)) {
                        total = pour(in, to, null, total);
                    }
                    out.setReadOnly();
                }
                if (!arm64(new File(parts, library))) throw new Refused("That driver isn't for 64-bit Android devices.");
                name = about.optString("name").replaceAll("\\s+", " ").trim();
                if (name.isEmpty()) name = library;
                if (name.length() > 60) name = name.substring(0, 60).trim();
                try { about.put("name", name); } catch (JSONException ignored) { }
                Files.write(new File(parts, "meta.json").toPath(), about.toString().getBytes(StandardCharsets.UTF_8));
            } catch (ZipException error) {
                throw new Refused("That file isn't a zip, or it is damaged.");
            }
            File kept = new File(folder(context), hash);
            folder(context).mkdirs();
            clear(kept);
            if (!parts.renameTo(kept)) throw new IOException("It could not be kept.");
            return name;
        } finally {
            zip.delete();
            clear(parts);
        }
    }

    /* its library, or null when it isn't there */
    static File library(Context context, String id) {
        JSONObject about = about(context, id);
        if (about == null) return null;
        String name = about.optString("libraryName");
        File library = new File(new File(folder(context), id), name);
        return name.matches("[A-Za-z0-9._+-]+\\.so") && library.isFile() ? library : null;
    }

    static String name(Context context, String id) {
        JSONObject about = about(context, id);
        return about == null ? "(gone)" : about.optString("name");
    }

    /* Turnip says so itself once it runs (glvk_device.cpp); one of Qualcomm's can't be told from the device's own */
    static boolean turnip(Context context, String id) {
        JSONObject about = about(context, id);
        if (about == null) return false;
        String said = (about.optString("name") + " " + about.optString("vendor") + " " + about.optString("description")).toLowerCase(Locale.ROOT);
        return said.contains("turnip") || said.contains("mesa");
    }

    static boolean isId(String id) { return id.matches("[0-9a-f]{16}"); }

    private static JSONObject about(Context context, String id) {
        if (!isId(id)) return null;
        try {
            return new JSONObject(new String(Files.readAllBytes(new File(new File(folder(context), id), "meta.json").toPath()), StandardCharsets.UTF_8));
        } catch (IOException | JSONException error) { return null; }
    }

    private static String last(String path) { return path.substring(path.lastIndexOf('/') + 1); }

    private static String copy(Context context, Uri from, File to) throws IOException {
        try (InputStream in = context.getContentResolver().openInputStream(from); OutputStream out = new FileOutputStream(to)) {
            if (in == null) throw new IOException("The file could not be opened.");
            MessageDigest digest = MessageDigest.getInstance("SHA-256");
            pour(in, out, digest, 0);
            byte[] sum = digest.digest();
            StringBuilder hash = new StringBuilder();
            for (int i = 0; i < 8; i++) hash.append(String.format(Locale.ROOT, "%02x", sum[i]));
            return hash.toString();
        } catch (NoSuchAlgorithmException error) { throw new IOException(error); }
    }

    private static long pour(InputStream in, OutputStream out, MessageDigest digest, long total) throws IOException {
        byte[] part = new byte[1 << 16];
        for (int n; (n = in.read(part)) > 0;) {
            total += n;
            if (total > MOST) throw new Refused("That file is too big to be a graphics driver.");
            if (digest != null) digest.update(part, 0, n);
            out.write(part, 0, n);
        }
        return total;
    }

    private static byte[] bytes(ZipFile file, ZipEntry entry, int most) throws IOException {
        java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream();
        try (InputStream in = file.getInputStream(entry)) {
            byte[] part = new byte[4096];
            for (int n; (n = in.read(part)) > 0;) {
                if (out.size() + n > most) throw new Refused("That driver's description can't be read.");
                out.write(part, 0, n);
            }
        }
        return out.toByteArray();
    }

    private static boolean arm64(File file) {
        if (!file.isFile()) return false;
        try (RandomAccessFile in = new RandomAccessFile(file, "r")) {
            byte[] head = new byte[20];
            in.readFully(head);
            return head[0] == 0x7f && head[1] == 'E' && head[2] == 'L' && head[3] == 'F' && head[4] == 2
                    && (head[18] & 0xff) == 183 && head[19] == 0;
        } catch (IOException error) { return false; }
    }

    private static void clear(File folder) {
        File[] files = folder.listFiles();
        if (files != null) for (File file : files) file.delete();
        folder.delete();
    }
}
