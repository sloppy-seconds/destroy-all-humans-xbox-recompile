package org.sloppyseconds.dah;

import android.content.Intent;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.os.Process;
import android.util.Log;

import org.libsdl.app.SDLActivity;

/** The game: SDL's activity around libmain.so, which has SDL linked in. */
public class GameActivity extends SDLActivity {
    /** Developer runs: "NAME=value" strings, set before the native code starts. */
    static final String EXTRA_ENV = "dah.env";

    private String[] mArguments = new String[0];

    @Override
    protected void onCreate(Bundle state) {
        Intent intent = getIntent();
        if (intent.getData() != null) {
            // The native side owns the descriptor from here; it lives as long as the process.
            try (ParcelFileDescriptor p = getContentResolver().openFileDescriptor(intent.getData(), "r")) {
                mArguments = new String[] { "--game-disc-fd", Integer.toString(p.detachFd()) };
            } catch (Exception e) {
                Log.e("dah", "cannot open the disc image", e);
                super.onCreate(state);
                finish();
                return;
            }
            // SDL would announce the intent's data as a dropped file.
            intent.setData(null);
        }
        super.onCreate(state);      // loads libmain.so; its main starts later, with the surface
        if (mBrokenLibraries)
            return;
        // Through the library, not Os.setenv: under arm64 translation (an x86 emulator)
        // the two have separate environments. SDL's own settings are in the manifest.
        nativeSetenv("HOME", getFilesDir().getPath());      // and the working directory (dah_android.c)
        nativeSetenv("TMPDIR", getCacheDir().getPath());
        // A frame's draws in a few render passes: these GPUs work in tiles, and each pass
        // is a load and a store of them all (src/dah_gpu_gather.h).
        nativeSetenv("DAH_GPU_GATHER", "1");
        if (getResources().getBoolean(R.bool.vr))
            nativeSetenv("DAH_XR", "1");        // the vr flavour; dah.env can turn it off
        String[] env = intent.getStringArrayExtra(EXTRA_ENV);  // debug builds only (DiscActivity)
        if (env != null) {
            for (String e : env) {
                int eq = e.indexOf('=');
                if (eq > 0)
                    nativeSetenv(e.substring(0, eq), e.substring(eq + 1));
            }
        }
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "main" };
    }

    @Override
    protected String[] getArguments() {
        return mArguments;
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        // The game's state is all statics: never start a second game in this process.
        if (isFinishing())
            Process.killProcess(Process.myPid());
    }
}
