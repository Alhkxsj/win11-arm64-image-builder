#pragma once
#include <stddef.h>
#include <stdint.h>
static inline int valid_count(int n) { return n == 2 || (n >= 4 && n <= 8); }
static inline int allowed(unsigned peer, unsigned uid, int count) {
  return uid >= 10000 && uid < 20000 && peer == uid && valid_count(count);
}
static inline int room(uint64_t kib) { return kib > 3000000; }
static inline int wire_ok(const unsigned char *p, size_t n, uint32_t sum,
                          int tail) {
  if (n > 16384 || tail != 170)
    return 0;
  while (n--)
    sum -= *p++;
  return !sum;
}
static inline int host_for(int index, int mode) {
  static const int boot[] = {0, 1, 2, 3, 1, 2, 3, 0};
  return mode == 0 ? boot[index] : mode == 1 ? index : index ? 1 : 4;
}
static inline int mode_for(int online, unsigned elapsed, unsigned idle) {
  return !online ? 0 : elapsed >= 110 && idle >= 15 ? 2 : 1;
}
// RestoreBreakpoint can report an already-removed breakpoint. The caller
// must independently confirm that the original instruction is present.
static inline int kd_status(uint32_t op, uint32_t status) {
  return status == 0 || (op == 0x3135 && status == 0xc0000001u);
}

enum result { START = 1, BUSY, FULL, MISSING, DENY, FAILED };
static inline int request(unsigned peer, unsigned uid, int n, int busy,
                          int ready, uint64_t kib) {
  if (!allowed(peer, uid, n))
    return DENY;
  if (busy)
    return BUSY;
  if (!ready)
    return MISSING;
  return room(kib) ? START : FULL;
}
