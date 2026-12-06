package org.axmol.cpp;

import android.app.Activity;
import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.UriPermission;
import android.database.Cursor;
import android.net.Uri;
import android.preference.PreferenceManager.OnActivityResultListener;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;

import dev.axmol.lib.AxmolEngine;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

// The file dialogs of filepicker.cpp: the system document picker (open, create, pick a folder) and the folder that
// auto-backups are copied to. Every answer goes back through a native method.
public final class ODFiles {
    private static final int PICKED = 0, CANCELLED = 1, UNAVAILABLE = 2;
    private static final String PREFS = "opendash_files", LINKED_URI = "linked_uri", LINKED_NAME = "linked_name";
    private static final String OCTET = "application/octet-stream";

    private interface Result {
        void on(boolean ok, Intent data);
    }

    private static final HashMap<Integer, Result> sWaiting = new HashMap<>();
    private static int sNextRequest = 0x4f00;
    private static boolean sListening;
    // the linked folder's writes, in order
    private static final ExecutorService sLinkedWriter = Executors.newSingleThreadExecutor();

    private static native void nativeOpened(int id, String[] paths, int status);
    private static native void nativeCounted(int id, int result);
    private static native void nativeNamed(int id, String name);

    private static Activity activity() { return AxmolEngine.getActivity(); }

    // starts the intent; `result` gets its answer, `unavailable` runs when no app handles it
    private static void start(final Intent intent, final Result result, final Runnable unavailable) {
        final Activity activity = activity();
        activity.runOnUiThread(() -> {
            if (!sListening) {
                sListening = true;
                AxmolEngine.addOnActivityResultListener(new OnActivityResultListener() {
                    @Override
                    public boolean onActivityResult(int request, int code, Intent data) {
                        Result r = sWaiting.remove(request);
                        if (r == null) return false;
                        r.on(code == Activity.RESULT_OK && data != null, data);
                        return true;
                    }
                });
            }
            int request = sNextRequest++;
            if (sNextRequest > 0x4fff) sNextRequest = 0x4f00;
            sWaiting.put(request, result);
            try {
                activity.startActivityForResult(intent, request);
            } catch (Exception e) {
                sWaiting.remove(request);
                unavailable.run();
            }
        });
    }

    private static String displayName(Uri uri, String fallback) {
        try (Cursor c = activity().getContentResolver().query(uri, new String[] { OpenableColumns.DISPLAY_NAME }, null, null, null)) {
            if (c != null && c.moveToFirst() && !c.isNull(0)) return c.getString(0);
        } catch (Exception e) {
            // the fallback
        }
        return fallback;
    }

    private static boolean write(Uri uri, byte[] data) {
        try (OutputStream os = activity().getContentResolver().openOutputStream(uri, "wt")) {
            if (os == null) return false;
            os.write(data);
            return true;
        } catch (Exception e) {
            return false;
        }
    }

    private static String clean(String name) {
        return name.replace('/', '_').replace('\\', '_');
    }

    // ---- open: copies in the cache folder ----
    public static void openFiles(final int id, final String mime, final boolean multiple) {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType(mime == null || mime.isEmpty() ? "*/*" : mime);
        intent.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, multiple);
        start(intent, (ok, data) -> {
            if (!ok) {
                nativeOpened(id, new String[0], CANCELLED);
                return;
            }
            final ArrayList<Uri> uris = new ArrayList<>();
            if (data.getClipData() != null) {
                for (int i = 0; i < data.getClipData().getItemCount(); i++) uris.add(data.getClipData().getItemAt(i).getUri());
            } else if (data.getData() != null) {
                uris.add(data.getData());
            }
            new Thread(() -> {
                File dir = new File(new File(activity().getCacheDir(), "odpick"), Integer.toString(id));
                dir.mkdirs();
                ArrayList<String> paths = new ArrayList<>();
                byte[] buffer = new byte[1 << 16];
                for (int i = 0; i < uris.size(); i++) {
                    File out = new File(dir, i + "_" + clean(displayName(uris.get(i), "file")));
                    try (InputStream in = activity().getContentResolver().openInputStream(uris.get(i));
                         OutputStream os = new FileOutputStream(out)) {
                        if (in == null) continue;
                        for (int n = in.read(buffer); n > 0; n = in.read(buffer)) os.write(buffer, 0, n);
                        paths.add(out.getAbsolutePath());
                    } catch (Exception e) {
                        out.delete();
                    }
                }
                nativeOpened(id, paths.toArray(new String[0]), paths.isEmpty() ? CANCELLED : PICKED);
            }).start();
        }, () -> nativeOpened(id, new String[0], UNAVAILABLE));
    }

    // ---- save one file where the player says ----
    public static void saveFile(final int id, final String name, final byte[] bytes) {
        Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType(OCTET);
        intent.putExtra(Intent.EXTRA_TITLE, name);
        start(intent, (ok, data) -> {
            if (!ok || data.getData() == null) {
                nativeCounted(id, -1);
                return;
            }
            final Uri uri = data.getData();
            new Thread(() -> nativeCounted(id, write(uri, bytes) ? 1 : 0)).start();
        }, () -> nativeCounted(id, -2));
    }

    // ---- save several files into a folder the player picks ----
    public static void saveFilesToFolder(final int id, final String[] names, final byte[][] bytes) {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        start(intent, (ok, data) -> {
            if (!ok || data.getData() == null) {
                nativeCounted(id, -1);
                return;
            }
            final Uri tree = data.getData();
            new Thread(() -> {
                ContentResolver resolver = activity().getContentResolver();
                Uri dir = DocumentsContract.buildDocumentUriUsingTree(tree, DocumentsContract.getTreeDocumentId(tree));
                int written = 0;
                for (int i = 0; i < names.length; i++) {
                    try {
                        Uri file = DocumentsContract.createDocument(resolver, dir, OCTET, names[i]);
                        if (file != null && write(file, bytes[i])) written++;
                    } catch (Exception e) {
                        // the next one
                    }
                }
                nativeCounted(id, written);
            }).start();
        }, () -> nativeCounted(id, -2));
    }

    // ---- the linked folder: kept across restarts with a persistable permission ----
    private static SharedPreferences prefs() {
        return activity().getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }

    private static Uri linkedTree() {
        String s = prefs().getString(LINKED_URI, null);
        if (s == null) return null;
        Uri uri = Uri.parse(s);
        for (UriPermission p : activity().getContentResolver().getPersistedUriPermissions())
            if (p.getUri().equals(uri) && p.isWritePermission()) return uri;
        return null;
    }

    public static void linkFolder(final int id) {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        intent.addFlags(Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION | Intent.FLAG_GRANT_READ_URI_PERMISSION
                        | Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
        start(intent, (ok, data) -> {
            if (!ok || data.getData() == null) {
                nativeNamed(id, "");
                return;
            }
            Uri tree = data.getData();
            try {
                activity().getContentResolver().takePersistableUriPermission(tree,
                        Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
            } catch (Exception e) {
                nativeNamed(id, "");
                return;
            }
            Uri old = linkedTree();
            if (old != null && !old.equals(tree)) release(old);
            Uri dir = DocumentsContract.buildDocumentUriUsingTree(tree, DocumentsContract.getTreeDocumentId(tree));
            String name = displayName(dir, tree.getLastPathSegment());
            prefs().edit().putString(LINKED_URI, tree.toString()).putString(LINKED_NAME, name).apply();
            nativeNamed(id, name);
        }, () -> nativeNamed(id, ""));
    }

    private static void release(Uri tree) {
        try {
            activity().getContentResolver().releasePersistableUriPermission(tree,
                    Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
        } catch (Exception e) {
            // already gone
        }
    }

    public static void unlinkFolder() {
        Uri tree = linkedTree();
        if (tree != null) release(tree);
        prefs().edit().remove(LINKED_URI).remove(LINKED_NAME).apply();
    }

    public static String linkedFolderName() {
        return linkedTree() == null ? "" : prefs().getString(LINKED_NAME, "");
    }

    // the child document named `name` in the linked folder, null when there is none
    private static Uri child(Uri tree, String name) {
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, DocumentsContract.getTreeDocumentId(tree));
        String[] columns = { DocumentsContract.Document.COLUMN_DOCUMENT_ID, DocumentsContract.Document.COLUMN_DISPLAY_NAME };
        try (Cursor c = activity().getContentResolver().query(children, columns, null, null, null)) {
            while (c != null && c.moveToNext())
                if (name.equals(c.getString(1))) return DocumentsContract.buildDocumentUriUsingTree(tree, c.getString(0));
        } catch (Exception e) {
            // none
        }
        return null;
    }

    public static void linkedFolderWrite(final String name, final byte[] bytes) {
        sLinkedWriter.execute(() -> {
            Uri tree = linkedTree();
            if (tree == null) return;
            try {
                Uri file = child(tree, name);
                if (file == null) {
                    Uri dir = DocumentsContract.buildDocumentUriUsingTree(tree, DocumentsContract.getTreeDocumentId(tree));
                    file = DocumentsContract.createDocument(activity().getContentResolver(), dir, OCTET, name);
                }
                if (file != null) write(file, bytes);
            } catch (Exception e) {
                // the local copy stays
            }
        });
    }

    public static void linkedFolderRemove(final String name) {
        sLinkedWriter.execute(() -> {
            Uri tree = linkedTree();
            if (tree == null) return;
            try {
                Uri file = child(tree, name);
                if (file != null) DocumentsContract.deleteDocument(activity().getContentResolver(), file);
            } catch (Exception e) {
                // already gone
            }
        });
    }

    public static boolean openLinkedFolder() {
        Uri tree = linkedTree();
        if (tree == null) return false;
        Uri dir = DocumentsContract.buildDocumentUriUsingTree(tree, DocumentsContract.getTreeDocumentId(tree));
        Intent intent = new Intent(Intent.ACTION_VIEW);
        intent.setDataAndType(dir, DocumentsContract.Document.MIME_TYPE_DIR);
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK);
        try {
            activity().startActivity(intent);
            return true;
        } catch (Exception e) {
            return false;
        }
    }
}
