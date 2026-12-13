#include "UartLoopbackProbe.h"
#include <cassert>
#include <iostream>

int main() {
  UartLoopbackProbe probe;
  assert(!probe.receivePong(1) && !probe.expire(5000));
  probe.start(1, 100);
  // A reply from another board, without a returned local ping, is not loopback.
  assert(!probe.receivePong(1));
  probe.receivePing(2);
  assert(!probe.receivePong(1));
  probe.receivePing(1);
  assert(!probe.receivePong(2));
  assert(probe.receivePong(1));
  assert(!probe.pending() && !probe.receivePong(1));
  probe.start(2, 100);
  assert(!probe.expire(1099));
  assert(probe.expire(1100));
  probe.receivePing(2);
  assert(!probe.receivePong(2));  // Late echo cannot pass an expired test.
  probe.start(3, UINT32_MAX - 499);
  assert(!probe.expire(499));
  assert(probe.expire(500));  // Millisecond counter wraparound.
  probe.start(4, 1000);
  probe.receivePing(3);
  assert(!probe.receivePong(3));  // Stale packet from previous test.
  probe.receivePing(4);
  assert(probe.receivePong(4));
  std::cout << "Loopback verification: ordering, sequence matching, timeout and wraparound passed.\n";
}
