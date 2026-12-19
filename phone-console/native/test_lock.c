#include "lock.h"
#include <assert.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

int main(void) {
  char path[] = "/tmp/xnj-lock-XXXXXX";
  int fd = mkstemp(path);
  assert(fd >= 0);
  close(fd);
  int held = -1, other = -1;
  assert(reserve("/dev/null/not-a-lock", &other) == FAILED);
  assert(reserve(path, &held) == START);
  assert(reserve(path, &other) == BUSY);
  int p[2];
  assert(!pipe(p));
  pid_t pid = fork();
  assert(pid >= 0);
  if (!pid) {
    close(p[0]);
    assert(!fcntl(p[1], F_SETFD, FD_CLOEXEC));
    execl("/bin/sleep", "sleep", "3", (char *)NULL);
    _exit(127);
  }
  close(p[1]);
  close(held);
  char b;
  assert(read(p[0], &b, 1) == 0);
  close(p[0]);
  assert(reserve(path, &other) == BUSY);
  stop_child(pid);
  assert(waitpid(pid, NULL, WNOHANG) == -1 && errno == ECHILD);
  assert(reserve(path, &other) == START);
  close(other);
  unlink(path);
  puts("cross-process disk lock checks passed");
}
