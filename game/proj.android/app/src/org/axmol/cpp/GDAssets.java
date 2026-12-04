package org.axmol.cpp;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.res.AssetManager;
import android.net.Uri;
import android.preference.PreferenceManager.OnActivityResultListener;

import dev.axmol.lib.AxmolEngine;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

// Geometry Dash's files on the phone: the installed app's assets, or the assets of an APK the player picks.
public final class GDAssets {
    private static final String PACKAGE = "com.robtopx.geometryjump";
    private static final int PICK_REQUEST = 0x4744;

    public static final int IDLE = 0, WORKING = 1, DONE = 2, FAILED = 3;
    private static volatile int sState = IDLE;
    private static volatile int sFiles = 0;
    private static Context sGDContext;
    private static boolean sListening;

    // the installed Geometry Dash's assets, null when it is not installed
    public static AssetManager installed() {
        try {
            sGDContext = AxmolEngine.getActivity().createPackageContext(PACKAGE, 0);
            return sGDContext.getAssets();
        } catch (Exception e) {
            return null;
        }
    }

    private static File folder() {
        return new File(AxmolEngine.getActivity().getFilesDir(), "gd");
    }

    // the folder a picked APK's assets were copied to ("" when there is none)
    public static String copied() {
        File assets = new File(folder(), "assets");
        return assets.isDirectory() ? assets.getAbsolutePath() : "";
    }

    public static int state() { return sState; }
    public static int files() { return sFiles; }

    // opens the system file picker; the chosen APK's assets are then copied on a worker thread
    public static void pick() {
        if (sState == WORKING) return;
        final Activity activity = AxmolEngine.getActivity();
        activity.runOnUiThread(() -> {
            if (!sListening) {
                sListening = true;
                AxmolEngine.addOnActivityResultListener(new OnActivityResultListener() {
                    @Override
                    public boolean onActivityResult(int request, int result, Intent data) {
                        if (request != PICK_REQUEST) return false;
                        if (result == Activity.RESULT_OK && data != null && data.getData() != null) copyFrom(data.getData());
                        return true;
                    }
                });
            }
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            intent.addCategory(Intent.CATEGORY_OPENABLE);
            intent.setType("*/*");
            try {
                activity.startActivityForResult(intent, PICK_REQUEST);
            } catch (Exception e) {
                sState = FAILED;
            }
        });
    }

    private static void copyFrom(final Uri apk) {
        sState = WORKING;
        sFiles = 0;
        new Thread(() -> {
            File target = folder();
            File partial = new File(target.getParentFile(), "gd.partial");
            delete(partial);
            delete(target);
            boolean found = false;
            try (InputStream in = AxmolEngine.getActivity().getContentResolver().openInputStream(apk);
                 ZipInputStream zip = new ZipInputStream(in)) {
                String root = partial.getCanonicalPath() + File.separator;
                byte[] buffer = new byte[1 << 16];
                for (ZipEntry entry = zip.getNextEntry(); entry != null; entry = zip.getNextEntry()) {
                    String name = entry.getName();
                    if (entry.isDirectory() || !name.startsWith("assets/")) continue;
                    File out = new File(partial, name);
                    if (!out.getCanonicalPath().startsWith(root)) continue;
                    out.getParentFile().mkdirs();
                    try (OutputStream os = new FileOutputStream(out)) {
                        for (int n = zip.read(buffer); n > 0; n = zip.read(buffer)) os.write(buffer, 0, n);
                    }
                    if (name.equals("assets/GJ_GameSheet03-hd.png")) found = true;
                    sFiles++;
                }
            } catch (Exception e) {
                found = false;
            }
            if (found && partial.renameTo(target)) {
                sState = DONE;
            } else {
                delete(partial);
                sState = FAILED;
            }
        }).start();
    }

    private static void delete(File file) {
        File[] children = file.listFiles();
        if (children != null) for (File child : children) delete(child);
        file.delete();
    }
}
