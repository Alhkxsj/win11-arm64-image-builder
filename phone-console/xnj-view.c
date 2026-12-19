#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#define W 1280
#define H 720
#define BYTES (W * H * 4)
static int ctl = -1;
static unsigned char down[768];
struct input {
  uint16_t device, type, code, pad;
  int value;
};
static void emit(int d, int t, int code, int v) {
  if (ctl < 0)
    return;
  struct input e = {d, t, code, 0, v};
  if (send(ctl, &e, sizeof(e), MSG_NOSIGNAL) != sizeof(e)) {
    close(ctl);
    ctl = -1;
    return;
  }
  if (t == 1 && code < 768)
    down[code] = v != 0;
}
static void release(void) {
  for (int k = 1; k < 768; k++)
    if (down[k])
      emit(k >= 272, 1, k, 0);
  emit(0, 0, 0, 0);
  emit(1, 0, 0, 0);
}
static int framefd(int pid) {
  char dir[80], path[420], val[420] = {0};
  snprintf(dir, sizeof dir, "/proc/%d", pid);
  snprintf(path, sizeof path, "%s/exe", dir);
  struct stat exe, actual;
  if (stat(path, &exe) || stat("/home/zl/xnj-lab/watch", &actual) ||
      exe.st_ino != actual.st_ino || exe.st_dev != actual.st_dev)
    return -1;
  snprintf(path, sizeof path, "%s/cwd", dir);
  struct stat a, b;
  if (stat(path, &a) || stat(".", &b) || a.st_ino != b.st_ino ||
      a.st_dev != b.st_dev)
    return -1;
  snprintf(dir, sizeof dir, "/proc/%d/fd", pid);
  DIR *fds = opendir(dir);
  if (!fds)
    return -1;
  struct dirent *ent;
  int fd = -1;
  while ((ent = readdir(fds))) {
    snprintf(path, sizeof path, "%s/%s", dir, ent->d_name);
    memset(val, 0, sizeof val);
    if (readlink(path, val, sizeof val - 1) > 0 &&
        strstr(val, "memfd:crosvm_guest") && !stat(path, &a) &&
        a.st_size == 4299161600LL) {
      fd = open(path, O_RDONLY | O_CLOEXEC);
      break;
    }
  }
  closedir(fds);
  return fd;
}
int main(int argc, char **argv) {
  if (argc != 2)
    return 1;
  int pid = atoi(argv[1]);
  if (pid <= 1)
    return 2;
  int fd = framefd(pid);
  if (fd < 0) {
    fprintf(stderr, "Wrong VM or framebuffer\n");
    return 3;
  }
  const uint32_t *src = mmap(NULL, BYTES, PROT_READ, MAP_SHARED, fd, 0);
  close(fd);
  if (src == MAP_FAILED)
    return 4;
  Display *d = XOpenDisplay(NULL);
  if (!d) {
    fprintf(stderr, "No X11 display\n");
    return 5;
  }
  int s = DefaultScreen(d), width = DisplayWidth(d, s) * 9 / 10;
  if (width > W)
    width = W;
  int height = width * H / W;
  Window win =
      XCreateSimpleWindow(d, RootWindow(d, s), 0, 0, width, height, 0, 0, 0);
  XSelectInput(d, win,
               ExposureMask | StructureNotifyMask | FocusChangeMask |
                   KeyPressMask | KeyReleaseMask | ButtonPressMask |
                   ButtonReleaseMask | PointerMotionMask);
  Atom del = XInternAtom(d, "WM_DELETE_WINDOW", False);
  XSetWMProtocols(d, win, &del, 1);
  struct sockaddr_un addr = {.sun_family = AF_UNIX, .sun_path = "viewer.sock"};
  ctl = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
  if (connect(ctl, (void *)&addr, sizeof(addr))) {
    close(ctl);
    ctl = -1;
  }
  XStoreName(d, win,
             ctl < 0 ? "xnj | Windows 11 ARM64 - View only"
                     : "xnj | Windows 11 ARM64");
  XMapWindow(d, win);
  XImage *im = NULL;
  GC gc = DefaultGC(d, s);
  int ox = 0, oy = 0, bw = width, bh = height, dirty = 1, mapped = 1,
      frames = 0;
  uint32_t *snap = malloc(BYTES);
  if (!snap)
    return 6;
  printf("window=0x%lx input=%d size=%dx%d\n", win, ctl >= 0, width, height);
  fflush(stdout);
  while (!kill(pid, 0)) {
    while (XPending(d)) {
      XEvent x;
      XNextEvent(d, &x);
      if (x.type == ClientMessage && (Atom)x.xclient.data.l[0] == del)
        goto done;
      if (x.type == FocusOut) {
        release();
        continue;
      }
      if (x.type == UnmapNotify)
        mapped = 0;
      if (x.type == MapNotify)
        mapped = 1;
      if (x.type == Expose)
        dirty = 1;
      if (x.type == ConfigureNotify) {
        width = x.xconfigure.width;
        height = x.xconfigure.height;
        dirty = 1;
        if (im) {
          XDestroyImage(im);
          im = NULL;
        }
        XClearWindow(d, win);
      }
      if (ctl < 0)
        continue;
      if (x.type == KeyPress || x.type == KeyRelease) {
        int k = x.xkey.keycode - 8;
        if (k > 0 && k < 248) {
          emit(0, 1, k, x.type == KeyPress);
          emit(0, 0, 0, 0);
        }
      }
      if (x.type == ButtonPress || x.type == ButtonRelease ||
          x.type == MotionNotify) {
        int a = (x.type == MotionNotify ? x.xmotion.x : x.xbutton.x) - ox;
        int b = (x.type == MotionNotify ? x.xmotion.y : x.xbutton.y) - oy;
        if (a >= 0 && a < bw && b >= 0 && b < bh) {
          emit(1, 3, 0, a * W / bw);
          emit(1, 3, 1, b * H / bh);
        } else if (x.type != ButtonRelease)
          continue;
        if (x.type != MotionNotify) {
          int btn = x.xbutton.button;
          if (btn >= 1 && btn <= 3)
            emit(1, 1,
                 btn == 1   ? 272
                 : btn == 3 ? 273
                            : 274,
                 x.type == ButtonPress);
          if ((btn == 4 || btn == 5) && x.type == ButtonPress)
            emit(1, 2, 8, btn == 4 ? 1 : -1);
        }
        emit(1, 0, 0, 0);
      }
    }
    if (!mapped || width < 16 || height < 16) {
      usleep(100000);
      continue;
    }
    if (!im) {
      bw = width;
      bh = width * H / W;
      if (bh > height) {
        bh = height;
        bw = height * W / H;
      }
      ox = (width - bw) / 2;
      oy = (height - bh) / 2;
      im = XCreateImage(d, DefaultVisual(d, s), DefaultDepth(d, s), ZPixmap, 0,
                        NULL, bw, bh, 32, 0);
      if (!im || im->bits_per_pixel != 32)
        return 7;
      im->data = malloc((size_t)im->bytes_per_line * bh);
      if (!im->data)
        return 8;
    }
    if (dirty || memcmp(snap, src, BYTES)) {
      memcpy(snap, src, BYTES);
      for (int y = 0; y < bh; y++) {
        uint32_t *row = (uint32_t *)(im->data + y * im->bytes_per_line);
        const uint32_t *in = snap + (y * H / bh) * W;
        if (bw == W)
          memcpy(row, in, W * 4);
        else
          for (int a = 0; a < bw; a++)
            row[a] = in[a * W / bw];
      }
      XPutImage(d, win, gc, im, 0, 0, ox, oy, bw, bh);
      XSync(d, False);
      dirty = 0;
      if (++frames == 1 || frames % 100 == 0) {
        printf("frames=%d\n", frames);
        fflush(stdout);
      }
    }
    usleep(50000);
  }
done:
  release();
  if (ctl >= 0)
    close(ctl);
  if (im)
    XDestroyImage(im);
  free(snap);
  munmap((void *)src, BYTES);
  XCloseDisplay(d);
  return 0;
}
