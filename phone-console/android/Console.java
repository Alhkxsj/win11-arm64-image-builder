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
  LinearLayout panel;
  TextView hint;
  Button start;
  int cores = 4;
  boolean pending;
  volatile LocalServerSocket startup;
  volatile int attempt;

  TextView line(String text, int size, int color) {
    TextView v = new TextView(this);
    v.setText(text);
    v.setTextSize(size);
    v.setTextColor(color);
    v.setGravity(Gravity.CENTER);
    return v;
  }
  android.graphics.drawable.GradientDrawable tile(int color) {
    android.graphics.drawable.GradientDrawable g =
        new android.graphics.drawable.GradientDrawable();
    g.setColor(color);
    g.setCornerRadius(dp(12));
    return g;
  }
  void launcher(FrameLayout pane) {
    panel = new LinearLayout(this);
    panel.setOrientation(LinearLayout.VERTICAL);
    panel.setGravity(Gravity.CENTER);
    panel.setBackgroundColor(0xff0b1421);
    ScrollView scroll = new ScrollView(this);
    scroll.setFillViewport(true);
    scroll.addView(panel);
    scroll.setTag("launch");
    pane.addView(scroll, new FrameLayout.LayoutParams(-1, -1));
    panel.addView(line("xnj   /   本机虚拟机", 13, 0xff72e1c4));
    TextView title = line("Windows 11", 32, 0xfff2f6ff);
    title.setTypeface(Typeface.DEFAULT_BOLD);
    title.setPadding(0, dp(6), 0, dp(2));
    panel.addView(title);
    panel.addView(line("ARM64     ·     4 GiB 内存     ·     1280 × 720", 14,
                       0xffb5c5dc));
    LinearLayout row = new LinearLayout(this);
    row.setGravity(Gravity.CENTER);
    row.setPadding(0, dp(18), 0, dp(12));
    panel.addView(row);
    for (int n : new int[] {2, 4, 5, 6, 7, 8}) {
      TextView v = line(n + " 核", 14, 0xfff2f6ff);
      v.setTag(n);
      v.setSelected(n == cores);
      v.setBackground(tile(n == cores ? 0xff235c76 : 0xff1b2b41));
      LinearLayout.LayoutParams lp =
          new LinearLayout.LayoutParams(dp(56), dp(44));
      lp.setMargins(dp(3), 0, dp(3), 0);
      row.addView(v, lp);
      v.setOnClickListener(view -> {
        if (pending || ready)
          return;
        cores = n;
        for (int i = 0; i < row.getChildCount(); i++) {
          View item = row.getChildAt(i);
          boolean selected = (Integer)item.getTag() == cores;
          item.setBackground(tile(selected ? 0xff235c76 : 0xff1b2b41));
          item.setSelected(selected);
        }
        hint.setText(cores > 4 ? "高核数实验模式，耗电和发热会增加"
                               : "建议使用 4 核，关机请用 Windows 开始菜单");
      });
    }
    start = new Button(this);
    start.setAllCaps(false);
    start.setText("启动 Windows");
    start.setTextColor(0xff08232a);
    start.setTextSize(16);
    start.setTypeface(Typeface.DEFAULT_BOLD);
    start.setBackground(tile(0xff76e2c7));
    panel.addView(start, new LinearLayout.LayoutParams(dp(366), dp(49)));
    hint = line("建议使用 4 核，关机请用 Windows 开始菜单", 13, 0xffb5c5dc);
    hint.setPadding(dp(8), dp(12), dp(8), dp(4));
    panel.addView(hint);
    start.setOnClickListener(v -> boot());
  }
  void message(String s, boolean wait) {
    pending = wait;
    hint.setText(s);
    start.setText(wait ? "正在连接…" : "启动 Windows");
    start.setEnabled(!wait);
  }
  void cancelBoot() {
    ++attempt;
    LocalServerSocket x = startup;
    if (x != null)
      try {
        x.close();
      } catch (IOException ignored) {
      }
    pending = false;
  }
  void boot() {
    if (ready || pending)
      return;
    int id = ++attempt, chosen = cores;
    message("正在联系手机上的 xnj 服务", true);
    start.postDelayed(() -> {
      if (attempt == id && pending && !ready) {
        cancelBoot();
        message("连接超时，请检查 KernelSU 启动服务", false);
      }
    }, 12000);
    new Thread(() -> {
      int result = 0;
      try (LocalServerSocket srv =
               new LocalServerSocket("org.xnj.console.start1")) {
        startup = srv;
        if (attempt != id)
          return;
        try (LocalSocket peer = srv.accept()) {
          if (peer.getPeerCredentials().getUid() != 1000 || attempt != id)
            return;
          peer.setSoTimeout(4000);
          peer.getOutputStream().write(chosen);
          result = peer.getInputStream().read();
        }
      } catch (IOException e) {
        android.util.Log.i("xnj", e.toString());
      }
      int status = result;
      runOnUiThread(() -> {
        if (attempt != id || ready)
          return;
        switch (status) {
        case 1:
          message("正在启动 " + chosen + " 核虚拟机，请等待引导菜单倒计时结束",
                  true);
          break;
        case 2:
          message("虚拟机已运行，正在重新连接", true);
          break;
        case 3:
          message("手机空间不足，请至少留出 3 GiB", false);
          break;
        case 4:
          message("缺少系统盘、固件或虚拟化设备", false);
          break;
        case 5:
          message("启动请求未通过配对检查", false);
          break;
        default:
          message("未能启动，请检查本机服务和日志", false);
        }
      });
    }, "xnj-launch").start();
  }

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
    FrameLayout pane = new FrameLayout(this);
    root.addView(pane, new LinearLayout.LayoutParams(0, -1, 1));
    pane.addView(screen, new FrameLayout.LayoutParams(-1, -1));
    launcher(pane);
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
    button(l, "安全\n选项", () -> {
      if (!ready)
        return;
      send(4, 29, 1);
      send(4, 56, 1);
      key(111);
      send(4, 56, 0);
      send(4, 29, 0);
    });
    l.getChildAt(l.getChildCount() - 1).setContentDescription("Ctrl+Alt+Del");
    button(l, "收起", () -> moveTaskToBack(true));
    setContentView(root);
  }
  void report(int id, boolean active) {
    runOnUiThread(() -> {
      if (generation != id)
        return;
      boolean wasReady = ready;
      ready = active;
      ((View)panel.getParent())
          .setVisibility(active ? View.GONE : View.VISIBLE);
      if (active) {
        cancelBoot();
        message("连接成功", false);
      } else if (wasReady)
        message("已断开，正在等待虚拟机连接", false);
      state.setText(active ? "xnj\n已连接" : "xnj\n未连接");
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
    cancelBoot();
    message("正在检查连接，已启动的虚拟机会自动重连", false);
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
        if (generation != id)
          return;
        try (LocalSocket peer = srv.accept()) {
          if (generation != id || peer.getPeerCredentials().getUid() != 1000)
            continue;
          connection = peer;
          peer.setSoTimeout(6000);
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
