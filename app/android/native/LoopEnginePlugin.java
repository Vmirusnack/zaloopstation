package com.loopstudio.app;

import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.provider.DocumentsContract;
import android.util.Base64;
import androidx.activity.result.ActivityResult;
import com.getcapacitor.JSArray;
import com.getcapacitor.JSObject;
import com.getcapacitor.Plugin;
import com.getcapacitor.PluginCall;
import com.getcapacitor.PluginMethod;
import com.getcapacitor.annotation.ActivityCallback;
import com.getcapacitor.annotation.CapacitorPlugin;
import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.Locale;

/**
 * Bridge between the page and the native Loop Engine (libloopengine.so).
 * The page sends one JSON command per call and receives the engine's reply lines as "msg" events;
 * a small thread asks the engine for its state about 30 times a second.
 */
@CapacitorPlugin(name = "LoopEngine")
public class LoopEnginePlugin extends Plugin {
  private static boolean loaded = false;
  private volatile boolean running = false;
  private Thread poller;

  private static native String nStart();
  private static native String nCommand(String line);
  private static native String nPoll();
  private static native void nStop();

  @PluginMethod
  public void start(PluginCall call) {
    JSObject r = new JSObject();
    if (Build.VERSION.SDK_INT < 26) {
      r.put("ok", false);
      r.put("error", "The native engine needs Android 8 or newer");
      call.resolve(r);
      return;
    }
    try {
      if (!loaded) {
        System.loadLibrary("loopengine");
        loaded = true;
      }
      String why = nStart();
      if (why != null && !why.isEmpty()) {
        r.put("ok", false);
        r.put("error", why);
        call.resolve(r);
        return;
      }
      startPoller();
      r.put("ok", true);
      call.resolve(r);
    } catch (Throwable t) {
      r.put("ok", false);
      r.put("error", String.valueOf(t.getMessage() != null ? t.getMessage() : t));
      call.resolve(r);
    }
  }

  @PluginMethod
  public void send(PluginCall call) {
    if (loaded) {
      try {
        String line = call.getString("json", "");
        emit(nCommand(line));
      } catch (Throwable ignored) {
      }
    }
    call.resolve();
  }

  @PluginMethod
  public void stop(PluginCall call) {
    running = false;
    if (loaded) {
      try {
        nStop();
      } catch (Throwable ignored) {
      }
    }
    call.resolve();
  }

  /* ---- a whole folder of samples: the system folder picker, then the audio files inside it (subfolders too) ---- */
  private static final int MAX_FILES = 5000;
  private static final long MAX_BYTES = 60L * 1024 * 1024;

  @PluginMethod
  public void pickFolder(PluginCall call) {
    Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
    i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
    startActivityForResult(call, i, "folderResult");
  }

  @ActivityCallback
  private void folderResult(PluginCall call, ActivityResult result) {
    if (call == null) return;
    final Intent data = result == null ? null : result.getData();
    if (data == null || data.getData() == null) {
      JSObject c = new JSObject();
      c.put("cancelled", true);
      call.resolve(c);
      return;
    }
    final Uri tree = data.getData();
    new Thread(() -> {
      JSObject r = new JSObject();
      try {
        String rootId = DocumentsContract.getTreeDocumentId(tree);
        String nm = rootId;
        int cut = Math.max(nm.lastIndexOf(':'), nm.lastIndexOf('/'));
        if (cut >= 0 && cut < nm.length() - 1) nm = nm.substring(cut + 1);
        if (nm.isEmpty()) nm = "Folder";
        JSArray files = new JSArray();
        int[] count = {0};
        walk(tree, rootId, "", files, count, 0);
        r.put("name", nm);
        r.put("files", files);
        r.put("truncated", count[0] >= MAX_FILES);
      } catch (Throwable t) {
        r.put("error", String.valueOf(t.getMessage() != null ? t.getMessage() : t));
      }
      call.resolve(r);
    }, "loopengine-folder").start();
  }

  private static boolean isAudio(String name, String mime) {
    if (mime != null && mime.startsWith("audio/")) return true;
    String n = name == null ? "" : name.toLowerCase(Locale.ROOT);
    return n.matches(".*\\.(wav|wave|mp3|ogg|oga|opus|flac|m4a|aac|aif|aiff)$");
  }

  private void walk(Uri tree, String docId, String rel, JSArray out, int[] count, int depth) {
    if (depth > 12 || count[0] >= MAX_FILES) return;
    Uri kids = DocumentsContract.buildChildDocumentsUriUsingTree(tree, docId);
    ArrayList<String[]> dirs = new ArrayList<>();
    try (Cursor c = getContext().getContentResolver().query(kids, new String[] {
        DocumentsContract.Document.COLUMN_DOCUMENT_ID, DocumentsContract.Document.COLUMN_DISPLAY_NAME,
        DocumentsContract.Document.COLUMN_MIME_TYPE, DocumentsContract.Document.COLUMN_SIZE }, null, null, null)) {
      if (c == null) return;
      while (c.moveToNext() && count[0] < MAX_FILES) {
        String id = c.getString(0), name = c.getString(1), mime = c.getString(2);
        long size = c.isNull(3) ? 0 : c.getLong(3);
        if (DocumentsContract.Document.MIME_TYPE_DIR.equals(mime)) {
          dirs.add(new String[] {id, name});
        } else if (isAudio(name, mime)) {
          JSObject f = new JSObject();
          f.put("path", rel.isEmpty() ? name : rel + "/" + name);
          f.put("uri", DocumentsContract.buildDocumentUriUsingTree(tree, id).toString());
          f.put("size", size);
          out.put(f);
          count[0]++;
        }
      }
    } catch (Throwable ignored) {
    }
    for (String[] d : dirs) walk(tree, d[0], rel.isEmpty() ? d[1] : rel + "/" + d[1], out, count, depth + 1);
  }

  /** The bytes of one file from the picked folder, as base64. */
  @PluginMethod
  public void readFile(PluginCall call) {
    final String uri = call.getString("uri", "");
    new Thread(() -> {
      JSObject r = new JSObject();
      try (InputStream in = getContext().getContentResolver().openInputStream(Uri.parse(uri))) {
        if (in == null) throw new RuntimeException("cannot open");
        ByteArrayOutputStream bo = new ByteArrayOutputStream(1 << 16);
        byte[] buf = new byte[1 << 16];
        int n;
        while ((n = in.read(buf)) > 0) {
          bo.write(buf, 0, n);
          if (bo.size() > MAX_BYTES) throw new RuntimeException("too big");
        }
        r.put("b64", Base64.encodeToString(bo.toByteArray(), Base64.NO_WRAP));
      } catch (Throwable t) {
        r.put("error", String.valueOf(t.getMessage() != null ? t.getMessage() : t));
      }
      call.resolve(r);
    }, "loopengine-read").start();
  }

  private void emit(String lines) {
    if (lines == null || lines.isEmpty()) return;
    for (String l : lines.split("\n")) {
      if (l.isEmpty()) continue;
      JSObject o = new JSObject();
      o.put("line", l);
      notifyListeners("msg", o);
    }
  }

  private synchronized void startPoller() {
    if (running) return;
    running = true;
    poller = new Thread(() -> {
      while (running) {
        try {
          emit(nPoll());
          Thread.sleep(33);
        } catch (InterruptedException e) {
          return;
        } catch (Throwable t) {
          // keep going: a missed state message does not matter
        }
      }
    }, "loopengine-poll");
    poller.setDaemon(true);
    poller.start();
  }

  @Override
  protected void handleOnDestroy() {
    running = false;
    if (loaded) {
      try {
        nStop();
      } catch (Throwable ignored) {
      }
    }
    super.handleOnDestroy();
  }
}
