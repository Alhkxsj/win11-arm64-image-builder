// Use real stream sockets, including a virtio device disappearing
// before the VMM main process has exited.
#define main xnj_program
#include "xnj.c"
#undef main
#include <assert.h>
static void take(int fd, int kind, int code, int value) {
  unsigned char e[8];
  assert(recv(fd, e, sizeof e, MSG_WAITALL) == 8);
  uint32_t words[2];
  memcpy(words, e, sizeof words);
  assert(words[0] == (unsigned)(kind | (code << 16)) &&
         words[1] == (unsigned)value);
}
int main(void) {
  int k[2], m[2];
  assert(socketpair(AF_UNIX, SOCK_STREAM, 0, k) == 0);
  assert(socketpair(AF_UNIX, SOCK_STREAM, 0, m) == 0);
  keyfd = k[0];
  mousefd = m[0];
  input(4, 29, 1);
  take(k[1], 1, 29, 1);
  take(k[1], 0, 0, 0);
  input(1, 18, 72);
  take(m[1], 3, 0, 18);
  take(m[1], 3, 1, 72);
  take(m[1], 1, 272, 1);
  take(m[1], 0, 0, 0);
  release_input();
  take(m[1], 1, 272, 0);
  take(m[1], 0, 0, 0);
  take(k[1], 1, 29, 0);
  take(k[1], 0, 0, 0);
  assert(!held && !down[29]);
  assert(send(k[1], "LED", 3, 0) == 3);
  assert(device_alive(k[0]));
  close(k[1]);
  assert(!device_alive(k[0]));
  puts("native disconnect checks passed");
}
