#include "policy.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
  assert(allowed(10483, 10483, 4));
  assert(!allowed(10483, 10484, 4));
  assert(!allowed(1000, 1000, 4));
  for (int i = 0; i < 256; i++)
    assert(valid_count(i) == (i == 2 || (i >= 4 && i <= 8)));
  assert(!room(3000000) && room(3000001));
  unsigned char p[] = {255, 2, 7};
  assert(wire_ok(p, 3, 264, 170) && !wire_ok(p, 3, 263, 170) &&
         !wire_ok(p, 3, 264, 171));
  assert(host_for(4, 0) == 1 && host_for(7, 0) == 0);
  assert(host_for(7, 1) == 7 && host_for(1, 2) == 1 && host_for(6, 2) == 1 &&
         host_for(0, 2) == 4);
  assert(mode_for(0, 0, 0) == 0 && mode_for(1, 12, 4) == 1 &&
         mode_for(1, 140, 20) == 2 && mode_for(1, 140, 1) == 1);
  assert(kd_status(0x3135, 0xc0000001) && kd_status(0x3130, 0));
  assert(!kd_status(0x3131, 0xc0000001) && !kd_status(0x3135, 0xc0000005));
  assert(request(10483, 10483, 4, 0, 1, 4096000) == START);
  assert(request(10482, 10483, 4, 0, 1, 4096000) == DENY);
  assert(request(10483, 10483, 3, 0, 1, 4096000) == DENY);
  assert(request(10483, 10483, 8, 1, 1, 4096000) == BUSY);
  assert(request(10483, 10483, 4, 0, 0, 4096000) == MISSING);
  assert(request(10483, 10483, 4, 0, 1, 2999999) == FULL);
  puts("native policy checks passed");
}
