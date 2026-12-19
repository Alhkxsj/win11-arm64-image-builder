#include <X11/Xlib.h>
#include <stdlib.h>
#include <string.h>
int main(int argc, char **argv) {
  Display *d = XOpenDisplay(NULL);
  if (!d || argc != 2)
    return 1;
  Window w = strtoul(argv[1], NULL, 0);
  char *s = NULL;
  if (!XFetchName(d, w, &s) || !s || strncmp(s, "xnj | Windows 11 ARM64", 22))
    return 2;
  XMapRaised(d, w);
  XEvent e = {0};
  e.xclient.type = ClientMessage;
  e.xclient.window = w;
  e.xclient.message_type = XInternAtom(d, "_NET_ACTIVE_WINDOW", False);
  e.xclient.format = 32;
  e.xclient.data.l[0] = 1;
  e.xclient.data.l[1] = CurrentTime;
  XSendEvent(d, DefaultRootWindow(d), False,
             SubstructureNotifyMask | SubstructureRedirectMask, &e);
  XSync(d, False);
  XCloseDisplay(d);
  return 0;
}
