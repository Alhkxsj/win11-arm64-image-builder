// The Activity briefly opens a second local socket on explicit launch.
// No incoming connection, command line, filename or network port.
static int serving(void) {
  int lock = open(STATE "/service.lock",
                  O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
  check(lock >= 0);
  if (flock(lock, LOCK_EX | LOCK_NB)) {
    check(errno == EWOULDBLOCK);
    return 0;
  }
  int running = 0;
  for (;;) {
    if (running > 0 && waitpid(running, NULL, WNOHANG) == running)
      running = 0;
    int s = endpoint("org.xnj.console.start1", 0);
    if (s >= 0) {
      byte n = 0;
      struct ucred peer;
      socklen_t pl = sizeof(peer);
      if (recv(s, &n, 1, 0) == 1 &&
          !getsockopt(s, SOL_SOCKET, SO_PEERCRED, &peer, &pl)) {
        int vm = -1;
        byte res =
            request(peer.uid, appuid, n, running != 0, ready(), freekib());
        if (res == START)
          res = reserve(STATE "/vm.lock", &vm);
        if (res == START) {
          int forked = fork();
          if (!forked) {
            close(s);
            close(lock);
            _exit(run(n, vm));
          }
          close(vm);
          if (forked < 0)
            res = FAILED;
          else {
            running = forked;
            usleep(300000);
            if (waitpid(running, NULL, WNOHANG) == running) {
              res = FAILED;
              running = 0;
            }
          }
        }
        sendall(s, &res, 1);
      }
      close(s);
    }
    sleep(2);
  }
}
