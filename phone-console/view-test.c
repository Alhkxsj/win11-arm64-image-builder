#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
int main(int argc, char **argv) {
  if (argc < 3)
    return 1;
  Display *d = XOpenDisplay(NULL);
  if (!d)
    return 2;
  Window w = strtoul(argv[1], NULL, 0);
  char *title = NULL;
  if (!XFetchName(d, w, &title) || !title ||
      strcmp(title, "xnj | Windows 11 ARM64"))
    return 3;
  XWindowAttributes a;
  XGetWindowAttributes(d, w, &a);
  if (a.map_state != IsViewable)
    return 4;
  if (!strcmp(argv[2], "capture")) {
    XImage *im = XGetImage(d, w, 0, 0, a.width, a.height, AllPlanes, ZPixmap);
    if (!im || im->bits_per_pixel != 32)
      return 5;
    printf("%d %d\n", a.width, a.height);
    for (int y = 0; y < a.height; y++)
      fwrite(im->data + y * im->bytes_per_line, 4, a.width, stdout);
    XDestroyImage(im);
  } else if (!strcmp(argv[2], "key") && argc == 4) {
    KeySym sym = XStringToKeysym(argv[3]);
    if (sym == NoSymbol)
      return 6;
    for (int i = 0; i < 2; i++) {
      XEvent x = {0};
      x.xkey.display = d;
      x.xkey.window = w;
      x.xkey.keycode = XKeysymToKeycode(d, sym);
      x.xkey.type = i ? KeyRelease : KeyPress;
      XSendEvent(d, w, False, i ? KeyReleaseMask : KeyPressMask, &x);
      XSync(d, False);
      usleep(120000);
    }
  } else if (!strcmp(argv[2], "click") && argc == 5) {
    int bw = a.width, bh = bw * 720 / 1280;
    if (bh > a.height) {
      bh = a.height;
      bw = bh * 1280 / 720;
    }
    for (int i = 0; i < 2; i++) {
      XEvent x = {0};
      x.xbutton.display = d;
      x.xbutton.window = w;
      x.xbutton.button = 1;
      x.xbutton.x = (a.width - bw) / 2 + atoi(argv[3]) * bw / 1280;
      x.xbutton.y = (a.height - bh) / 2 + atoi(argv[4]) * bh / 720;
      x.xbutton.type = i ? ButtonRelease : ButtonPress;
      XSendEvent(d, w, False, i ? ButtonReleaseMask : ButtonPressMask, &x);
      XSync(d, False);
      usleep(120000);
    }
  } else
    return 7;
  XCloseDisplay(d);
}
