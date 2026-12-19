#pragma once
#include "policy.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>

// Inherit across exec. If the supervisor dies, the VMM retains its lease
// until it has stopped using the disk.
static inline int reserve(const char *path, int *fd) {
  *fd = open(path, O_CREAT | O_RDWR | O_NOFOLLOW, 0600);
  if (*fd < 0)
    return FAILED;
  if (!flock(*fd, LOCK_EX | LOCK_NB))
    return START;
  int why = errno;
  close(*fd);
  *fd = -1;
  errno = why;
  return why == EWOULDBLOCK ? BUSY : FAILED;
}
static inline void stop_child(pid_t pid) {
  if (pid <= 0)
    return;
  kill(pid, SIGTERM);
  for (int i = 0; i < 80; i++) {
    int r = waitpid(pid, NULL, WNOHANG);
    if (r == pid || (r < 0 && errno == ECHILD))
      return;
    usleep(50000);
  }
  kill(pid, SIGKILL);
  while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {
  }
}
