// Synchronous KD exchange for the local Windows 26100.4349 test guest.
// See ../local.py for the reference implementation and board assumptions.
#pragma once
typedef unsigned char byte;
typedef uint32_t U;
typedef uint64_t Q;
static Q kernel;
static U seq = 0x80800000, handle, prev;
static int to_guest, from_guest, seen, patched, online_mask;
static byte reply[16384], wire[65536];
static size_t have, len;
static U word(const void *a) {
  U u;
  memcpy(&u, a, 4);
  return u;
}
static Q quad(const void *a) {
  Q q;
  memcpy(&q, a, 8);
  return q;
}
static void setq(void *a, Q q) { memcpy(a, &q, 8); }
static void setw(void *a, U v) { memcpy(a, &v, 4); }
static void sendpkt(int kind, U id, const void *body, size_t n) {
  byte pkt[4096] = {0};
  check(n + 17 <= sizeof(pkt));
  setw(pkt, n ? 0x30303030 : 0x69696969);
  setw(pkt + 4, kind | (n << 16));
  setw(pkt + 8, id);
  U sum = 0;
  if (n) {
    memcpy(pkt + 16, body, n);
    for (size_t j = 0; j < n; j++)
      sum += pkt[16 + j];
    pkt[n + 16] = 170;
  }
  setw(pkt + 12, sum);
  size_t total = 16 + (n ? n + 1 : 0);
  check(write(to_guest, pkt, total) == (ssize_t)total);
}
static void req(U type, const void *args, size_t n, const void *extra,
                size_t size) {
  byte buf[512] = {0};
  check(n <= 40 && size <= sizeof(buf) - 56);
  setw(buf, type);
  if (n)
    memcpy(buf + 16, args, n);
  if (size)
    memcpy(buf + 56, extra, size);
  sendpkt(2, seq, buf, 56 + size);
  seq ^= 1;
}
static void discard(size_t n) {
  have -= n;
  memmove(wire, wire + n, have);
}
static int receive(int busy) {
  static unsigned reset, space;
  for (;;) {
    if (child_done)
      return -1;
    unsigned now = seconds_now();
    if (now != space) {
      space = now;
      check(freekib() > 1757812);
    }
    if (!seen && now - started > 120)
      check(0 && "KD handshake timeout");
    if (!seen && now - started > 60 && now - reset > 5) {
      sendpkt(6, 0, NULL, 0);
      reset = now;
    }
    ssize_t r = read(from_guest, wire + have, sizeof(wire) - have);
    if (r < 0 && errno == EINTR)
      continue;
    check(r >= 0);
    have += r;
    if (have < 16) {
      usleep(busy ? 1500 : 12000);
      continue;
    }
    U lead = word(wire), id = word(wire + 8), k = word(wire + 4) & 65535;
    if (lead == 0x69696969) {
      discard(16);
      continue;
    }
    len = word(wire + 4) >> 16;
    if (lead != 0x30303030 || len > sizeof(reply)) {
      discard(1);
      continue;
    }
    if (have < len + 17) {
      usleep(1000);
      continue;
    }
    if (!wire_ok(wire + 16, len, word(wire + 12), wire[16 + len])) {
      discard(1);
      continue;
    }
    memcpy(reply, wire + 16, len);
    discard(len + 17);
    sendpkt(4, id & ~0x800U, NULL, 0);
    if (id == prev)
      continue;
    prev = id;
    if (k == 3) {
      if (len > 16)
        fprintf(stderr, "KD %.*s\n", (int)len - 16, reply + 16);
      continue;
    }
    if (k == 11) {
      check(len >= 64 && word(reply) == 0x3430);
      setw(reply + 4, 0xc000000f);
      sendpkt(11, seq, reply, 64);
      seq ^= 1;
      continue;
    }
    if (k == 2 || k == 7)
      return (int)k;
  }
}
static void rpc(U op, const void *args, size_t n, const void *extra, size_t z) {
  req(op, args, n, extra, z);
  check(receive(1) == 2 && len >= 56 && word(reply) == op &&
        kd_status(op, word(reply + 8)));
}
static byte *readmem(Q addr, U n) {
  check(addr > 0xffff000000000000ULL && n <= 1024);
  U arg[] = {addr, addr >> 32, n, 0};
  rpc(0x3130, arg, sizeof(arg), NULL, 0);
  check(len == 56 + n);
  return reply + 56;
}
static void expect(Q offset, const void *bytes, U n) {
  check(!memcmp(readmem(kernel + offset, n), bytes, n));
}
static void writemem(Q addr, const void *src, U n) {
  U a[] = {addr, addr >> 32, n, 0};
  rpc(0x3131, a, sizeof(a), src, n);
  check(!memcmp(readmem(addr, n), src, n));
}
static void context(byte *ctx, Q pc) {
  rpc(0x3132, NULL, 0, NULL, 0);
  check(len == 968 && quad(reply + 56 + 264) == pc);
  memcpy(ctx, reply + 56, 912);
}
static void resume_ctx(const byte *ctx) {
  for (U i = 0; i < 912; i += 32) {
    U a[] = {i, i == 896 ? 16 : 32, 912};
    rpc(0x3160, a, 12, ctx + i, a[1]);
  }
  U get[] = {0, 912, 0};
  rpc(0x315f, get, 12, NULL, 0);
  check(len == 968 && !memcmp(reply + 56, ctx, 912));
}
#define CPU_ON 0x4a3dfc
static void arm_break(void) {
  Q site = kernel + CPU_ON;
  expect(CPU_ON, "\xe0\x01\x3f\xd6", 4);
  rpc(0x3134, &site, 8, NULL, 0);
  handle = word(reply + 24);
  check(handle);
}
static U branch(U a, U b) { return 0x14000000 | (((b - a) >> 2) & 0x3ffffff); }
static void timer_fix(void) {
  expect(296, "\x50\x45\0\0\x64\xaa\x22\0\x25\x64\xe9\xeb", 12);
  expect(376, "\0\xa0\x24\x01\0\x08\0\0\x2a\x2b\xaf\0", 12);
  U src = 0x213428, dst = 0x665c00, end = 0x2133d0;
  U old[] = {0xd51be34a, branch(src, end)}, ret[] = {0xa8c27bfd, 0xa8c153f3};
  byte zero[244] = {0};
  expect(src - 4, old, 8);
  expect(end, ret, 8);
  expect(dst, zero, 24);
  U code[] = {0xd53be330, 0x36000090, 0x927efa10,
              0xd51be330, 0xd5033fdf, branch(dst + 20, end)};
  U b = branch(src, dst);
  writemem(kernel + dst, code, 24);
  writemem(kernel + src, &b, 4);
  src = 0x2b9260;
  dst = 0x665c40;
  expect(src, "\x7f\x23\x03\xd5\xf3\x53\xbb\xa9", 8);
  expect(0x61b0d0, "\x23\0\x80\xd2\x84\x55\x82\xd2", 8);
  expect(dst, zero, 244);
  byte pmu[245];
  int fd = open(ROOT "/pmu.bin", O_RDONLY);
  check(fd >= 0 && read(fd, pmu, sizeof(pmu)) == 244);
  close(fd);
  setw(pmu + 0x48, branch(dst + 0x48, 0x61b0d0) | 0x80000000);
  setw(pmu + 0xf0, branch(dst + 0xf0, src + 4));
  for (U j = 0; j < 244; j += 32)
    writemem(kernel + dst + j, pmu + j, j == 224 ? 20 : 32);
  b = branch(src, dst);
  writemem(kernel + src, &b, 4);
  arm_break();
  patched = 1;
  fprintf(stderr, "TIMER CNTVCT confirmed\n");
}
static void cpu_on(void) {
  byte ctx[912];
  context(ctx, kernel + CPU_ON);
  Q core = quad(ctx + 16), entry = quad(ctx + 24), arg = quad(ctx + 32),
    target = quad(ctx + 128);
  check(quad(ctx + 8) == 0xc4000003 && target == kernel + 0x4936f0 &&
        core > 0 && core < (Q)cores);
  check(!(online_mask & (1 << core)) && entry >= 0x80000000 &&
        entry < 0x180000000ULL && !(entry & 3));
  check(entry < 0xfee00000 || entry >= 0xfee08000);
  if (!online_mask) {
    expect(0x47da28, "\x09\xf5\x40\xb9\xc9\0\x28\x36", 8);
    Q ctrl = quad(readmem(kernel + 0xc100f8, 8));
    check(word(readmem(ctrl + 0xf4, 4)) == 0x82b);
    U flags = 0x80b;
    writemem(ctrl + 0xf4, &flags, 4);
  }
  check(mailbox && !memcmp(mailbox, "GZPSCI01", 8));
  byte *page = mailbox + core * 4096;
  U code[] = {0x10000009, 0xa9444120, 0xb40000b0, 0xd280002a, 0xf900292a,
              0xd5033f9f, 0xd61f0200, 0xd503205f, 0x17ffffff};
  check(!memcmp(page, code, sizeof(code)) && !quad(page + 64) &&
        !quad(page + 72) && !quad(page + 80));
  setq(page + 64, arg);
  setq(page + 72, entry);
  atomic_thread_fence(memory_order_seq_cst);
  check(!msync(page, 4096, MS_SYNC) && quad(page + 64) == arg &&
        quad(page + 72) == entry);
  online_mask |= 1 << core;
  rpc(0x3135, &handle, 4, NULL, 0);
  expect(CPU_ON, "\xe0\x01\x3f\xd6", 4);
  if (online_mask != (1 << cores) - 2)
    arm_break();
  setq(ctx + 24, 0xfee00000 + 4096 * core);
  setq(ctx + 32, 0);
  setq(ctx + 248, kernel + CPU_ON + 4);
  setq(ctx + 264, target);
  resume_ctx(ctx);
  fprintf(stderr, "PSCI handoff %llu\n", (unsigned long long)core);
}
static void debug_guest(void) {
  for (;;) {
    int k = receive(0);
    if (k < 0)
      return;
    check(k == 7 && len >= 32);
    seen = 1;
    U result = 0x10002;
    if (word(reply) == 0x3031) {
      check(len >= 48);
      U n = word(reply + 32);
      check(n <= len);
      if (n) {
        char path[1024] = {0};
        check(n < sizeof(path));
        memcpy(path, reply + len - n, n);
        if (!kernel && strcasestr(path, "ntoskrnl.exe"))
          kernel = quad(reply + 40);
        if (kernel && !patched && strcasestr(path, "\\disk.sys"))
          timer_fix();
        else if (!online && online_mask == (1 << cores) - 2) {
          for (int i = 1; i < cores; i++)
            check(quad(mailbox + i * 4096 + 80) == 1);
          U count = word(readmem(kernel + 0xe08a80, 4)),
            barrier = word(readmem(kernel + 0xe08c4c, 4));
          fprintf(stderr, "KeNumberProcessors %u KiBarrierWait %u\n", count,
                  barrier);
          check((int)count == cores && !barrier);
          online = seconds_now();
        }
      }
    } else {
      Q pc = quad(reply + 24);
      check(kernel && len >= 36 && word(reply + 32) == 0x80000003);
      if (pc && pc < (1ULL << 48))
        result = 0x80010001;
      else if (handle && pc == kernel + CPU_ON)
        cpu_on();
      else {
        check(pc == kernel + 0x201370);
        byte ctx[912];
        context(ctx, pc);
        setq(ctx + 264, pc + 4);
        resume_ctx(ctx);
      }
    }
    req(0x3136, &result, 4, NULL, 0);
  }
}
