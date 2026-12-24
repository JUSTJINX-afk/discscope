package io.github.justjinx_afk.discscope;

import android.app.Activity;
import android.content.Intent;
import android.database.Cursor;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Process;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;
import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import org.libsdl.app.SDLActivity;

/** The parts of DiscScope that need Android itself. sdl.cpp calls these methods. */
public class MainActivity extends SDLActivity {
    static native void picked(byte[][] songs);

    // Android can rebuild a running app's screen, for example after a theme change. SDL quits when that happens, so start again.
    // This has to come first, because the program is gone by the time super.onDestroy() is done.
    @Override protected void onDestroy() {
        if (isChangingConfigurations()) startActivity(new Intent(this, RestartActivity.class).putExtra("old", Process.myPid()).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
        super.onDestroy();
    }

    public void pick(final boolean folder) {
        runOnUiThread(() -> {
            Intent i = new Intent(folder ? Intent.ACTION_OPEN_DOCUMENT_TREE : Intent.ACTION_OPEN_DOCUMENT);
            if (!folder) i.addCategory(Intent.CATEGORY_OPENABLE).setType("*/*").putExtra(Intent.EXTRA_MIME_TYPES, new String[] { "audio/*", "application/ogg" }).putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
            try { startActivityForResult(i, folder ? 7002 : 7001); } catch (Exception e) { android.util.Log.w("DiscScope", "No file picker", e); }
        });
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        if (request != 7001 && request != 7002) { super.onActivityResult(request, result, data); return; }
        if (result != Activity.RESULT_OK || data == null) return;
        new Thread(() -> {
            ArrayList<byte[]> songs = new ArrayList<>();
            try {
                if (request == 7002) walk(data.getData(), DocumentsContract.getTreeDocumentId(data.getData()), songs, 0);
                else if (data.getClipData() != null) for (int i = 0; i < data.getClipData().getItemCount(); i++) add(data.getClipData().getItemAt(i).getUri(), null, songs);
                else if (data.getData() != null) add(data.getData(), null, songs);
            } catch (Exception e) { android.util.Log.w("DiscScope", "Can't read that", e); }
            picked(songs.toArray(new byte[0][]));
        }).start();
    }

    private void add(Uri u, String name, ArrayList<byte[]> out) {
        if (name == null) try (Cursor c = getContentResolver().query(u, new String[] { OpenableColumns.DISPLAY_NAME }, null, null, null)) { if (c != null && c.moveToFirst()) name = c.getString(0); }
        if (name != null) out.add((u + "\u0001" + name).getBytes(StandardCharsets.UTF_8));
    }

    private void walk(Uri tree, String id, ArrayList<byte[]> out, int depth) {
        String[] want = { DocumentsContract.Document.COLUMN_DOCUMENT_ID, DocumentsContract.Document.COLUMN_DISPLAY_NAME, DocumentsContract.Document.COLUMN_MIME_TYPE };
        try (Cursor c = getContentResolver().query(DocumentsContract.buildChildDocumentsUriUsingTree(tree, id), want, null, null, null)) {
            while (c != null && c.moveToNext()) {
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(c.getString(2))) { if (depth < 12) walk(tree, c.getString(0), out, depth + 1); }
                else add(DocumentsContract.buildDocumentUriUsingTree(tree, c.getString(0)), c.getString(1), out);
            }
        }
    }

    public byte[] fetch(String url) {
        HttpURLConnection c = null;
        try {
            c = (HttpURLConnection) new URL(url).openConnection(); c.setConnectTimeout(8000); c.setReadTimeout(8000); c.setUseCaches(false); c.setRequestProperty("User-Agent", "DiscScope");
            if (c.getResponseCode() != 200) return null;
            ByteArrayOutputStream o = new ByteArrayOutputStream(); byte[] b = new byte[2048]; int n;
            try (InputStream in = c.getInputStream()) { while (o.size() < 65536 && (n = in.read(b)) > 0) o.write(b, 0, n); }
            return o.toByteArray();
        } catch (Exception e) { return null; } finally { if (c != null) c.disconnect(); }
    }

    /** Draws a song name in letters the built-in font doesn't have, such as Japanese. */
    public byte[] letters(byte[] text, int h) {
        String s = new String(text, StandardCharsets.UTF_8); Paint p = new Paint(Paint.ANTI_ALIAS_FLAG); p.setTextSize(18); p.setTypeface(Typeface.DEFAULT_BOLD); p.setColor(0xffffffff);
        int w = Math.max(1, Math.min(4000, (int) p.measureText(s) + 2)); Bitmap b = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888); new Canvas(b).drawText(s, 0, 19, p);
        int[] px = new int[w * h]; b.getPixels(px, 0, w, 0, 0, w, h); b.recycle(); byte[] m = new byte[w * h]; for (int i = 0; i < m.length; i++) m[i] = (byte) (px[i] >>> 24); return m;
    }
}
