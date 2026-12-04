package com.loopstudio.app;

import android.os.Build;
import com.getcapacitor.JSObject;
import com.getcapacitor.Plugin;
import com.getcapacitor.PluginCall;
import com.getcapacitor.PluginMethod;
import com.getcapacitor.annotation.CapacitorPlugin;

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
