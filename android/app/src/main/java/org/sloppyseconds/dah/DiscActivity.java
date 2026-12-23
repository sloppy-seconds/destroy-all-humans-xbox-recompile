package org.sloppyseconds.dah;

import android.app.Activity;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.UriPermission;
import android.content.pm.ApplicationInfo;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import android.system.Os;
import android.system.OsConstants;
import android.system.StructStat;
import android.view.Gravity;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;

/**
 * The page before the game: which disc image to play. The system's file picker
 * grants this app one file, for good (a persisted permission), so no storage
 * permission is needed; the game reads the image through a descriptor. When the
 * picked file is not a plain file (a cloud provider, say), or the player prefers
 * it, the image is copied into the app's storage.
 *
 * With a usable disc this page goes straight to the game, once per start; coming
 * back from the game shows it. Whether the disc is this game is checked by the
 * native side (SHA-1 of its executable), which says so in a message box.
 */
public class DiscActivity extends Activity {
    private static final int PICK = 1, PICK_TO_COPY = 2;
    private static final String KEY_URI = "disc";

    private TextView mText;
    private Button mPlay, mChoose, mCopy, mDelete, mCancel;
    private volatile Thread mCopying;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        buildPage();
        if (state == null && getIntent().getStringArrayExtra(GameActivity.EXTRA_ENV) == null)
            refresh(true);
        else if (state == null)
            refresh(isDebuggable());
    }

    @Override
    protected void onStart() {
        super.onStart();
        if (mCopying == null)
            refresh(false);
    }

    @Override
    protected void onDestroy() {
        Thread t = mCopying;
        if (t != null)
            t.interrupt();
        super.onDestroy();
    }

    // ---- the page

    private Button button(LinearLayout to, int text, View.OnClickListener click) {
        Button b = new Button(this);
        b.setText(text);
        b.setOnClickListener(click);
        to.addView(b, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT,
                LinearLayout.LayoutParams.WRAP_CONTENT));
        return b;
    }

    private void buildPage() {
        int pad = (int) (24 * getResources().getDisplayMetrics().density);
        LinearLayout page = new LinearLayout(this);
        page.setOrientation(LinearLayout.VERTICAL);
        page.setGravity(Gravity.CENTER);
        page.setPadding(pad, pad, pad, pad);
        mText = new TextView(this);
        mText.setTextSize(18);
        mText.setPadding(0, 0, 0, pad);
        page.addView(mText);
        mPlay = button(page, R.string.play, v -> play());
        mChoose = button(page, R.string.choose, v -> pick(PICK));
        mCopy = button(page, R.string.copy, v -> pick(PICK_TO_COPY));
        mDelete = button(page, R.string.delete_copy, v -> {
            copyFile().delete();
            refresh(false);
        });
        mCancel = button(page, R.string.cancel, v -> {
            Thread t = mCopying;
            if (t != null)
                t.interrupt();
        });
        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
        scroll.addView(page);
        setContentView(scroll);
    }

    private void show(String text, boolean canPlay) {
        boolean copying = mCopying != null;
        mText.setText(text);
        mPlay.setVisibility(canPlay && !copying ? View.VISIBLE : View.GONE);
        mChoose.setVisibility(copying ? View.GONE : View.VISIBLE);
        mCopy.setVisibility(copying ? View.GONE : View.VISIBLE);
        mDelete.setVisibility(!copying && copyFile().exists() ? View.VISIBLE : View.GONE);
        mCancel.setVisibility(copying ? View.VISIBLE : View.GONE);
        if (canPlay)
            mPlay.requestFocus();
    }

    /** Looks at the current disc and says how things stand. */
    private void refresh(boolean start) {
        Uri disc = currentDisc();
        if (disc == null) {
            show(getString(R.string.need_disc), false);
            return;
        }
        String problem = check(disc);
        if (problem != null) {
            show(getString(R.string.lost_disc, problem), false);
            return;
        }
        show(getString(R.string.have_disc, nameOf(disc)), true);
        if (start)
            play();
    }

    private void play() {
        Uri disc = currentDisc();
        if (disc == null)
            return;
        Intent game = new Intent(this, GameActivity.class).setData(disc);
        // adb can start this activity with settings for a test run (android/README.md).
        // Any app could send them too, so only a debug build listens.
        String[] env = getIntent().getStringArrayExtra(GameActivity.EXTRA_ENV);
        if (env != null && isDebuggable())
            game.putExtra(GameActivity.EXTRA_ENV, env);
        if (getResources().getBoolean(R.bool.vr)) {
            // From a 2D panel to the immersive part of the app: a task of its own.
            game.setAction(Intent.ACTION_MAIN);
            game.addCategory("com.oculus.intent.category.VR");
            game.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        }
        startActivity(game);
    }

    private boolean isDebuggable() {
        return (getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE) != 0;
    }

    // ---- which disc

    private SharedPreferences prefs() {
        return getSharedPreferences("disc", MODE_PRIVATE);
    }

    /** The app's own folder on shared storage: big, removed with the app, and where a
     *  developer can put an image with adb push. */
    private File copyFile() {
        File dir = getExternalFilesDir(null);
        return new File(dir != null ? dir : getFilesDir(), "disc.iso");
    }

    private Uri currentDisc() {
        String s = prefs().getString(KEY_URI, null);
        if (s != null)
            return Uri.parse(s);
        return copyFile().exists() ? Uri.fromFile(copyFile()) : null;
    }

    private String nameOf(Uri uri) {
        if ("file".equals(uri.getScheme()))
            return getString(R.string.copied_name);
        try (Cursor c = getContentResolver().query(uri,
                new String[] { OpenableColumns.DISPLAY_NAME }, null, null, null)) {
            if (c != null && c.moveToFirst() && !c.isNull(0))
                return c.getString(0);
        } catch (Exception ignored) {
        }
        return uri.getLastPathSegment();
    }

    /** Null if the game can read this as a disc image, else why not. */
    private String check(Uri uri) {
        String name = nameOf(uri);
        try (ParcelFileDescriptor p = getContentResolver().openFileDescriptor(uri, "r")) {
            StructStat st = Os.fstat(p.getFileDescriptor());
            if (!OsConstants.S_ISREG(st.st_mode))
                return getString(R.string.needs_copy, name);
            // Where the volume starts, by disc format: third_party/xboxrecomp kernel_disc.c.
            byte[] want = "MICROSOFT*XBOX*MEDIA".getBytes(StandardCharsets.US_ASCII);
            for (long start : new long[] { 0, 0x18300000L, 0x0FD90000L, 0x02080000L }) {
                byte[] got = new byte[want.length];
                int n = Os.pread(p.getFileDescriptor(), got, 0, got.length, start + 32 * 2048);
                if (n == got.length && java.util.Arrays.equals(got, want))
                    return null;
            }
            return getString(R.string.not_disc, name);
        } catch (Exception e) {
            return getString(R.string.cannot_read, name, String.valueOf(e.getMessage()));
        }
    }

    // ---- choosing

    private void pick(int request) {
        // Any type: providers give .iso files several types, or none.
        startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT)
                .addCategory(Intent.CATEGORY_OPENABLE).setType("*/*")
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION
                        | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION), request);
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        Uri uri = data != null ? data.getData() : null;
        if (result != RESULT_OK || uri == null)
            return;
        if (request == PICK_TO_COPY) {
            copy(uri);
            return;
        }
        String problem = check(uri);
        if (problem != null) {
            show(problem, false);
            return;
        }
        try {
            getContentResolver().takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION);
        } catch (SecurityException e) {
            // This provider's grant ends with the app: a remembered choice would fail next time.
            show(getString(R.string.needs_copy, nameOf(uri)), false);
            return;
        }
        remember(uri);
        refresh(true);
    }

    private void remember(Uri uri) {
        for (UriPermission p : getContentResolver().getPersistedUriPermissions())
            if (!p.getUri().equals(uri))
                getContentResolver().releasePersistableUriPermission(p.getUri(),
                        Intent.FLAG_GRANT_READ_URI_PERMISSION);
        if (uri == null)
            prefs().edit().remove(KEY_URI).apply();
        else
            prefs().edit().putString(KEY_URI, uri.toString()).apply();
    }

    private void copy(Uri from) {
        File to = copyFile(), part = new File(to.getPath() + ".part");
        Thread t = new Thread(() -> {
            String problem = null;
            try (ParcelFileDescriptor p = getContentResolver().openFileDescriptor(from, "r");
                 InputStream in = new FileInputStream(p.getFileDescriptor());
                 OutputStream out = new FileOutputStream(part)) {
                long size = p.getStatSize(), done = 0, shown = -1;
                long free = part.getParentFile().getUsableSpace();
                if (size > free) {
                    problem = getString(R.string.no_space, size >> 20, free >> 20);
                } else {
                    byte[] buf = new byte[1 << 20];
                    int n;
                    while ((n = in.read(buf)) > 0) {
                        if (Thread.interrupted())
                            throw new InterruptedException();
                        out.write(buf, 0, n);
                        done += n;
                        if (done >> 24 != shown) {
                            shown = done >> 24;
                            String s = getString(R.string.copying, done >> 20, Math.max(size, done) >> 20);
                            runOnUiThread(() -> mText.setText(s));
                        }
                    }
                }
            } catch (InterruptedException e) {
                problem = "";
            } catch (Exception e) {
                problem = getString(R.string.cannot_read, nameOf(from), String.valueOf(e.getMessage()));
            }
            if (problem == null)
                problem = check(Uri.fromFile(part));
            if (problem == null && !part.renameTo(to))
                problem = getString(R.string.cannot_read, to.getName(), "rename");
            if (problem != null)
                part.delete();
            String p = problem;
            runOnUiThread(() -> {
                mCopying = null;
                if (p == null)
                    remember(null);
                if (p == null || p.isEmpty())
                    refresh(false);
                else
                    show(p, false);
            });
        }, "copy");
        mCopying = t;
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        show(getString(R.string.copying, 0, 0), false);
        t.start();
    }
}
