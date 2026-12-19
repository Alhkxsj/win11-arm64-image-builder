#define _GNU_SOURCE
#include "lock.h"
#include "policy.h"
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define ROOT "/data/local/xnj"
#define STATE ROOT "/state"
#define APP "/data/user/0/org.xnj.console"
#define FRAME (1280 * 720 * 4)
static int child, cores, kbd, mouse;
static unsigned appuid, started;
static _Atomic unsigned online, last_input;
static volatile sig_atomic_t child_done;
static unsigned char *fb, *mailbox;
static void fail(int line, const char *msg) {
  dprintf(2, "xnj failed line %d: %s (%s)\n", line, msg, strerror(errno));
  if (child > 0 && !child_done)
    stop_child(child);
  _exit(1);
}
#define check(e)                                                               \
  do {                                                                         \
    if (!(e))                                                                  \
      fail(__LINE__, #e);                                                      \
  } while (0)
static unsigned seconds_now(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ts.tv_sec;
}
static uint64_t freekib(void) {
  struct statvfs v;
  check(statvfs(STATE, &v) == 0);
  return (uint64_t)v.f_bavail * v.f_frsize / 1024;
}
#ifdef XNJ_FW_HANDOFF
typedef unsigned char byte;
typedef uint32_t U;
#define VM_NAME "xnjfw"
#define VM_IMAGE ROOT "/win-26100.fd"
#define VM_DISK STATE "/win-26100.qcow2"
#define GUEST_ACCESS PROT_READ
// Firmware owns the guest handoff. Only observe completion for scheduling.
// Keep all vCPUs on LITTLE cores for another ten seconds after the last AP.
static void monitor_guest(void) {
  unsigned complete = 0;
  while (!child_done) {
    unsigned now = seconds_now();
    check(freekib() > 1757812);
    if (!complete && !memcmp(mailbox, "GZPSCI01", 8)) {
      int i;
      for (i = 1; i < cores; i++) {
        uint64_t *ack = (uint64_t *)(mailbox + i * 4096 + 80);
        if (__atomic_load_n(ack, __ATOMIC_ACQUIRE) != 1)
          break;
      }
      if (i == cores) {
        complete = now;
        fprintf(stderr, "Firmware handoff cores=%d\n", cores);
      }
    }
    if (complete && !online && now - complete >= 10)
      online = now;
    usleep(250000);
  }
}
#else
#define VM_NAME "xnjkd"
#define VM_IMAGE ROOT "/secondary.fd"
#define VM_DISK STATE "/active.qcow2"
#define GUEST_ACCESS (PROT_READ | PROT_WRITE)
#include "kd.h"
#define monitor_guest debug_guest
#endif

static void dropped(void) {
  check(getuid() == 0 && geteuid() == 0);
  check(!setgroups(0, NULL) && !setgid(60000) && !setuid(1000));
  check(!prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) && getuid() == 1000 &&
        geteuid() == 1000);
  check(clearenv() == 0 && setenv("PATH", "/system/bin", 1) == 0 &&
        setenv("TMPDIR", STATE, 1) == 0);
  umask(077);
  signal(SIGPIPE, SIG_IGN);
  FILE *f = fopen(ROOT "/android.uid", "r");
  check(f && fscanf(f, "%u", &appuid) == 1);
  fclose(f);
  check(allowed(appuid, appuid, 4));
}
static int paired(int s) {
  struct ucred c;
  socklen_t n = sizeof(c);
  struct stat st;
  return !getsockopt(s, SOL_SOCKET, SO_PEERCRED, &c, &n) && c.uid == appuid &&
         !stat(APP, &st) && st.st_uid == appuid;
}
static int endpoint(const char *name, int server) {
  struct sockaddr_un a = {.sun_family = AF_UNIX};
  size_t n = strlen(name);
  check(n + 1 < sizeof(a.sun_path));
  memcpy(a.sun_path + !server, name, n);
  int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
  check(s >= 0);
  socklen_t size = offsetof(struct sockaddr_un, sun_path) + 1 + n;
  if (server) {
    check(!bind(s, (void *)&a, size) && !listen(s, 1));
    return s;
  }
  struct timeval tv = {2, 0};
  setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  if (connect(s, (void *)&a, size) || !paired(s)) {
    close(s);
    return -1;
  }
  return s;
}
static int sendall(int s, const void *data, size_t n) {
  const byte *p = data;
  while (n) {
    ssize_t r = send(s, p, n, MSG_NOSIGNAL);
    if (r <= 0)
      return 0;
    n -= r;
    p += r;
  }
  return 1;
}
static int keyfd, mousefd;
static unsigned char down[248];
static int held;
static void event(int fd, int kind, int code, int value) {
  struct {
    uint16_t kind, code;
    int32_t value;
  } e = {kind, code, value};
  sendall(fd, &e, 8);
}
static void input(int kind, int a, int b) {
  last_input = seconds_now();
  if ((kind == 1 || kind == 2) && a >= 0 && a < 1280 && b >= 0 && b < 720) {
    event(mousefd, 3, 0, a);
    event(mousefd, 3, 1, b);
    if (kind == 1)
      event(mousefd, 1, 272, held = 1);
  } else if (kind == 3)
    event(mousefd, 1, 272, held = 0);
  else if (kind == 4 && a > 0 && a < 248 && (b == 0 || b == 1)) {
    event(keyfd, 1, a, down[a] = b);
    event(keyfd, 0, 0, 0);
    return;
  } else if (kind == 5) {
    event(mousefd, 1, 273, 1);
    event(mousefd, 0, 0, 0);
    event(mousefd, 1, 273, 0);
  } else if (kind == 6 && (a == 1 || a == -1))
    event(mousefd, 2, 8, a);
  else
    return;
  event(mousefd, 0, 0, 0);
}
static void release_input(void) {
  if (held)
    input(3, 0, 0);
  for (int i = 1; i < 248; i++)
    if (down[i])
      input(4, i, 0);
}
static int device_alive(int fd) {
  unsigned char data[512];
  ssize_t got;
  do {
    got = recv(fd, data, sizeof(data), 0);
  } while (got < 0 && errno == EINTR);
  return got > 0;
}
static void *display(void *unused) {
  (void)unused;
  keyfd = accept(kbd, NULL, NULL);
  mousefd = accept(mouse, NULL, NULL);
  if (keyfd < 0 || mousefd < 0)
    return NULL;
  byte *frame = malloc(FRAME);
  check(frame);
  while (!child_done) {
    int app = endpoint("org.xnj.console.v1", 0);
    if (app < 0) {
      sleep(1);
      continue;
    }
    fprintf(stderr, "Android attached %u\n", appuid);
    int initial = 1, devices_closed = 0;
    unsigned heartbeat = 0;
    struct pollfd p[] = {
        {app, POLLIN, 0}, {keyfd, POLLIN, 0}, {mousefd, POLLIN, 0}};
    if (sendall(app, "XNJ1", 4))
      while (!child_done) {
        int r = poll(p, 3, 50);
        if (r < 0 && errno == EINTR)
          continue;
        if (r < 0)
          break;
        for (int i = 1; i < 3; i++)
          if (p[i].revents) {
            if (!device_alive(p[i].fd)) {
              devices_closed = 1;
              goto disconnected;
            }
          }
        if (p[0].revents) {
          U data[3];
          if (recv(app, data, 12, MSG_WAITALL) != 12)
            break;
          input(ntohl(data[0]), ntohl(data[1]), ntohl(data[2]));
        }
        unsigned now = seconds_now();
        if (initial || now >= heartbeat || memcmp(frame, fb, FRAME)) {
          memcpy(frame, fb, FRAME);
          if (!sendall(app, frame, FRAME))
            break;
          initial = 0;
          heartbeat = now + 1;
        }
      }
  disconnected:
    close(app);
    release_input();
    if (devices_closed)
      break;
    usleep(150000);
  }
  free(frame);
  return NULL;
}
static void *governor(void *unused) {
  (void)unused;
  int last = 0;
  while (!child_done) {
    unsigned now = seconds_now(), t = online, x = last_input;
    int mode = mode_for(t != 0, now - t, now - x);
    if (mode != last) {
      char root[96];
      snprintf(root, sizeof(root), "/proc/%d/task", child);
      DIR *tasks = opendir(root);
      if (!tasks)
        break;
      struct dirent *d;
      int changed = 0;
      while ((d = readdir(tasks))) {
        if (d->d_name[0] == '.')
          continue;
        int tid = atoi(d->d_name);
        char name[96];
        snprintf(name, sizeof(name), "/proc/%d/task/%d/comm", child, tid);
        FILE *f = fopen(name, "r");
        if (!f)
          continue;
        unsigned i;
        int found = fscanf(f, "crosvm_vcpu%u", &i);
        fclose(f);
        if (found != 1 || i >= (unsigned)cores)
          continue;
        cpu_set_t mask;
        CPU_ZERO(&mask);
        CPU_SET(host_for(i, mode), &mask);
        if (!sched_setaffinity(tid, sizeof(mask), &mask))
          changed++;
      }
      closedir(tasks);
      if (changed == cores) {
        last = mode;
        fprintf(stderr, "schedule %s cores=%d\n", mode == 1 ? "active" : "idle",
                cores);
      }
    }
    usleep(250000);
  }
  return NULL;
}
static void attach(void) {
  char dir[64];
  snprintf(dir, sizeof(dir), "/proc/%d/fd", child);
  for (int attempt = 0; attempt < 300 && !child_done; attempt++) {
    DIR *fds = opendir(dir);
    if (!fds && (errno == ENOENT || errno == EACCES)) {
      usleep(50000);
      continue;
    }
    check(fds);
    struct dirent *d;
    while ((d = readdir(fds))) {
      char target[256] = {0};
      if (readlinkat(dirfd(fds), d->d_name, target, sizeof(target) - 1) < 1 ||
          !strstr(target, "memfd:crosvm_guest"))
        continue;
      int flags = (GUEST_ACCESS & PROT_WRITE) ? O_RDWR : O_RDONLY;
      int f = openat(dirfd(fds), d->d_name, flags | O_CLOEXEC);
      struct stat st;
      if (f < 0)
        continue;
      if (!fstat(f, &st) && st.st_size == 0x100400000LL) {
        fb = mmap(NULL, FRAME, PROT_READ, MAP_SHARED, f, 0);
        mailbox = mmap(NULL, 32768, GUEST_ACCESS, MAP_SHARED, f,
                       0x7f200000);
        check(fb != MAP_FAILED && mailbox != MAP_FAILED);
        close(f);
        closedir(fds);
        return;
      }
      close(f);
    }
    closedir(fds);
    usleep(50000);
  }
  check(0 && "guest memory unavailable");
}
static int ready(void) {
  return !access(ROOT "/watch", X_OK) &&
         !access(ROOT "/lib/ld-linux-aarch64.so.1", X_OK) &&
         !access(VM_IMAGE, R_OK) &&
#ifndef XNJ_FW_HANDOFF
         !access(ROOT "/pmu.bin", R_OK) &&
#endif
         !access(VM_DISK, R_OK | W_OK) &&
         !access("/dev/gzvm", R_OK | W_OK) &&
         !access("/data/misc_ce/0/xnj/installed.qcow2", R_OK) &&
         !access("/data/misc_ce/0/xnj/checkpoint.qcow2", R_OK) &&
         !access("/data/misc_ce/0/xnj/windows.qcow2", R_OK);
}
static void done(int sig) {
  (void)sig;
  child_done = 1;
}
static int run(int n, int lease) {
  cores = n;
  check(lease >= 0 && valid_count(n) && ready() && room(freekib()));
  char dir[] = STATE "/run.XXXXXX";
  check(mkdtemp(dir) && !chdir(dir));
  FILE *latest = fopen(STATE "/latest", "w");
  check(latest);
  fprintf(latest, "%s\n", dir);
  fclose(latest);
  int log = open("vm.log", O_CREAT | O_WRONLY | O_CLOEXEC, 0600);
  int kd = open("kd.log", O_CREAT | O_WRONLY | O_CLOEXEC, 0600);
  check(log >= 0 && kd >= 0 && dup2(kd, 2) == 2);
  close(kd);
#ifndef XNJ_FW_HANDOFF
  check(!mkfifo("in", 0600));
  to_guest = open("in", O_RDWR | O_NONBLOCK | O_CLOEXEC);
  from_guest = open("uart", O_RDONLY | O_CREAT | O_CLOEXEC, 0600);
  check(to_guest >= 0 && from_guest >= 0);
#endif
  kbd = endpoint("key.sock", 1);
  mouse = endpoint("mouse.sock", 1);
  char count[8], affinity[96] = {0}, serial[512];
  snprintf(count, sizeof(count), "%u", (unsigned)n % 10);
  for (int i = 0; i < n; i++)
    snprintf(affinity + strlen(affinity), sizeof(affinity) - strlen(affinity),
             "%s%d=%d", i ? ":" : "", i, host_for(i, 0));
#ifdef XNJ_FW_HANDOFF
  snprintf(serial, sizeof(serial), "type=sink,hardware=serial,num=1");
#else
  snprintf(serial, sizeof(serial),
           "type=file,path=%s/uart,input=%s/in,hardware=serial,num=1", dir,
           dir);
#endif
  struct sigaction sa = {.sa_handler = done,
                         .sa_flags = SA_NOCLDSTOP | SA_RESTART};
  sigaction(SIGCHLD, &sa, NULL);
  started = last_input = seconds_now();
  int parent = getpid();
  child = fork();
  check(child >= 0);
  if (!child) {
    if (prctl(PR_SET_PDEATHSIG, SIGTERM) || getppid() != parent ||
        dup2(log, 1) < 0 || dup2(log, 2) < 0)
      _exit(126);
    execl(ROOT "/lib/ld-linux-aarch64.so.1", "ld-linux-aarch64.so.1",
          "--library-path", ROOT "/lib", ROOT "/watch", "--extended-status",
          "run", "--name", VM_NAME, "--mem", "4096", "--cpus", count,
          "--cpu-affinity", affinity, "--hypervisor", "geniezone",
          "--disable-sandbox", "--no-pmu", "--no-rng", "--no-smt", "--no-usb",
          "--simplefb", "width=1280,height=720,poll-hz=60", "--serial", serial,
          "--serial", "type=stdout,hardware=sbsa,num=1,console,earlycon",
          "--block", VM_DISK ",id=esp,bootindex=1,sparse=false",
          "--input", "keyboard[path=key.sock]", "--input",
          "absolute-mouse[path=mouse.sock,width=1280,height=720]",
          VM_IMAGE, (char *)NULL);
    _exit(127);
  }
  close(log);
  FILE *pid = fopen("vm.pid", "w");
  check(pid);
  fprintf(pid, "%d\n", child);
  fclose(pid);
  fprintf(stderr, "native uid=%d pid=%d affinity=%s\n", getuid(), child,
          affinity);
  attach();
  pthread_t screen, scheduler;
  check(!pthread_create(&screen, NULL, display, NULL) &&
        !pthread_create(&scheduler, NULL, governor, NULL));
  monitor_guest();
  int status = 0;
  check(waitpid(child, &status, 0) == child);
  fprintf(stderr, "status %d\n", status);
  return status == 0 ? 0 : 1;
}
#include "service.h"
int main(int argc, char **argv) {
  dropped();
  if (argc == 2 && !strcmp(argv[1], "serve"))
    return serving();
  if (argc == 3 && !strcmp(argv[1], "run") && strlen(argv[2]) == 1 &&
      valid_count(argv[2][0] - '0')) {
    int lease;
    int state = reserve(STATE "/vm.lock", &lease);
    if (state == BUSY) {
      puts("Already running. Open xnj.");
      return 0;
    }
    check(state == START);
    return run(argv[2][0] - '0', lease);
  }
  fprintf(stderr, "Usage: xnj serve | xnj run 2|4|5|6|7|8\n");
  return 2;
}
