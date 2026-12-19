package org.xnj.console;

import android.app.Activity;
import android.graphics.*;
import android.net.LocalServerSocket;
import android.net.LocalSocket;
import android.os.Bundle;
import android.os.SystemClock;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.nio.*;
import java.util.concurrent.*;

public final class Console extends Activity {
  static final int W = 1280, H = 720;
  final BlockingQueue<byte[]> queue = new ArrayBlockingQueue<>(256);
  final Bitmap bitmap = Bitmap.createBitmap(W, H, Bitmap.Config.ARGB_8888);
  final Paint paint = new Paint(Paint.FILTER_BITMAP_FLAG);
  volatile LocalSocket connection;
  volatile LocalServerSocket server;
  volatile int generation;
  Screen screen;
  TextView state;
  boolean ready;

  int dp(int n) {
    return (int)(getResources().getDisplayMetrics().density * n);
  }
  void send(int kind, int a, int b) {
    if (ready &&
        !queue.offer(
            ByteBuffer.allocate(12).putInt(kind).putInt(a).putInt(b).array()))
      disconnect();
  }
  void key(int code) {
    send(4, code, 1);
    send(4, code, 0);
  }
  class Screen extends View {
    Rect dst = new Rect();
    int pointer = -1;
    Screen() {
      super(Console.this);
      setBackgroundColor(Color.BLACK);
      setContentDescription("Windows 11 远程画面");
    }
    protected void onSizeChanged(int w, int h, int ow, int oh) {
      int x = Math.min(w, h * W / H), y = x * H / W;
      dst.set((w - x) / 2, (h - y) / 2, (w - x) / 2 + x, (h - y) / 2 + y);
    }
    protected void onDraw(Canvas c) {
      if (ready)
        synchronized (bitmap) { c.drawBitmap(bitmap, null, dst, paint); }
    }
    public boolean onTouchEvent(MotionEvent e) {
      if (!ready)
        return false;
      int act = e.getActionMasked();
      if (act == MotionEvent.ACTION_DOWN) {
        if (!dst.contains((int)e.getX(), (int)e.getY()))
          return false;
        pointer = e.getPointerId(0);
      }
      int i = e.findPointerIndex(pointer);
      if (pointer < 0)
        return false;
      if (act == MotionEvent.ACTION_POINTER_DOWN) {
        send(3, 0, 0);
        pointer = -1;
        return true;
      }
      if (act == MotionEvent.ACTION_CANCEL || i < 0) {
        send(3, 0, 0);
        pointer = -1;
        return true;
      }
      int x = Math.max(
          0, Math.min(W - 1, (int)((e.getX(i) - dst.left) * W / dst.width())));
      int y = Math.max(
          0, Math.min(H - 1, (int)((e.getY(i) - dst.top) * H / dst.height())));
      if (act == MotionEvent.ACTION_DOWN)
        send(1, x, y);
      if (act == MotionEvent.ACTION_MOVE)
        send(2, x, y);
      if (act == MotionEvent.ACTION_UP) {
        send(2, x, y);
        send(3, 0, 0);
        pointer = -1;
      }
      return true;
    }
  }
  public boolean dispatchKeyEvent(KeyEvent e) {
    int code = e.getScanCode();
    if (ready && code > 0 && code < 248 &&
        e.getKeyCode() != KeyEvent.KEYCODE_BACK &&
        e.getKeyCode() != KeyEvent.KEYCODE_VOLUME_UP &&
        e.getKeyCode() != KeyEvent.KEYCODE_VOLUME_DOWN) {
      send(4, code, e.getAction() == KeyEvent.ACTION_UP ? 0 : 1);
      return true;
    }
    return super.dispatchKeyEvent(e);
  }
  void button(LinearLayout l, String title, Runnable action) {
    TextView v = new TextView(this);
    v.setText(title);
    v.setTextSize(14);
    v.setGravity(Gravity.CENTER);
    v.setTextColor(0xffe0e9fd);
    v.setBackgroundResource(android.R.drawable.list_selector_background);
    v.setOnClickListener(view -> action.run());
    l.addView(v, new LinearLayout.LayoutParams(-1, 0, 1));
  }
  protected void onCreate(Bundle b) {
    super.onCreate(b);
    getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    getWindow().getDecorView().setSystemUiVisibility(5894);
    LinearLayout root = new LinearLayout(this);
    root.setBackgroundColor(0xff101925);
    screen = new Screen();
    root.addView(screen, new LinearLayout.LayoutParams(0, -1, 1));
    LinearLayout l = new LinearLayout(this);
    l.setOrientation(LinearLayout.VERTICAL);
    root.addView(l, new LinearLayout.LayoutParams(dp(78), -1));
    state = new TextView(this);
    state.setGravity(Gravity.CENTER);
    state.setTextSize(13);
    l.addView(state, new LinearLayout.LayoutParams(-1, 0, 1.25f));
    button(l, "开始", () -> key(125));
    button(l, "Esc", () -> key(1));
    button(l, "右键", () -> send(5, 0, 0));
    button(l, "上滚", () -> send(6, 1, 0));
    button(l, "下滚", () -> send(6, -1, 0));
    button(l, "收起", () -> moveTaskToBack(true));
    setContentView(root);
  }
  void report(int id, boolean active) {
    runOnUiThread(() -> {
      if (generation != id)
        return;
      ready = active;
      state.setText(active ? "xnj\n已连接" : "xnj\n等待主机");
      state.setTextColor(active ? 0xff64dfbf : 0xffffbc72);
      if (!active)
        screen.pointer = -1;
      screen.invalidate();
    });
  }
  void disconnect() {
    LocalSocket peer = connection;
    if (peer != null)
      try {
        peer.close();
      } catch (IOException ignored) {
      }
  }
  protected void onStart() {
    super.onStart();
    int id = ++generation;
    report(id, false);
    new Thread(() -> listen(id)).start();
  }
  protected void onStop() {
    ++generation;
    ready = false;
    disconnect();
    try {
      if (server != null)
        server.close();
    } catch (IOException ignored) {
    }
    super.onStop();
  }
  void listen(int id) {
    byte[] raw = new byte[W * H * 4];
    IntBuffer pixels =
        ByteBuffer.wrap(raw).order(ByteOrder.LITTLE_ENDIAN).asIntBuffer();
    int[] argb = new int[W * H];
    while (generation == id) {
      try (LocalServerSocket srv =
               new LocalServerSocket("org.xnj.console.v1")) {
        server = srv;
        try (LocalSocket peer = srv.accept()) {
          if (generation != id || peer.getPeerCredentials().getUid() != 1000)
            continue;
          connection = peer;
          queue.clear();
          DataInputStream in = new DataInputStream(peer.getInputStream());
          if (in.readInt() != 0x584e4a31)
            throw new IOException("bad hello");
          Thread input = new Thread(() -> {
            try {
              OutputStream out = peer.getOutputStream();
              while (generation == id) {
                byte[] pkt = queue.take();
                out.write(pkt);
              }
            } catch (Exception ex) {
              try {
                peer.close();
              } catch (IOException ignored) {
              }
            }
          });
          input.start();
          try {
            boolean first = true;
            while (generation == id) {
              in.readFully(raw);
              pixels.rewind();
              pixels.get(argb);
              for (int i = 0; i < argb.length; i++)
                argb[i] |= 0xff000000;
              synchronized (bitmap) {
                bitmap.setPixels(argb, 0, W, 0, 0, W, H);
              }
              if (first) {
                report(id, true);
                first = false;
              }
              screen.postInvalidateOnAnimation();
            }
          } finally {
            input.interrupt();
          }
        }
      } catch (IOException ex) {
        android.util.Log.i("xnj", ex.toString());
      }
      report(id, false);
      SystemClock.sleep(250);
    }
  }
}
