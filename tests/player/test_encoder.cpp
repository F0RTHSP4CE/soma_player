#include <cassert>
#include <cstdint>
#include <initializer_list>
#include <iostream>
#include "DetentEncoder.h"

int feed(DetentEncoder &decoder, std::initializer_list<uint8_t> states) {
  int result = 0;
  for (uint8_t state : states) result += decoder.update(state);
  return result;
}
int main() {
  DetentEncoder encoder;
  encoder.reset(3);
  // Neither direction may fire before the final transition into the detent.
  assert(feed(encoder, {3,1,0,2}) == 0);
  assert(encoder.update(3) == 1);
  assert(feed(encoder, {2,0,1}) == 0);
  assert(encoder.update(3) == -1);  // First reverse detent must not be swallowed.
  assert(feed(encoder, {1,0,2}) == 0);
  assert(encoder.update(3) == 1);   // Immediate reversal again, symmetric timing.

  // Partial turns and contact bounce must not shift the next detent boundary.
  assert(feed(encoder, {2,3,2,0,2,3}) == 0);
  assert(feed(encoder, {1,3,1,0,1,0,2,0,2}) == 0);
  assert(encoder.update(3) == 1);
  assert(feed(encoder, {2,3,2,0,2,0,1,0,1}) == 0);
  assert(encoder.update(3) == -1);
  assert(feed(encoder, {1,0,1,3}) == 0); // Reverse halfway, return to same detent.
  assert(feed(encoder, {2,0,1,3}) == -1);

  // Replay the first on-device three-CW/three-CCW capture, including duplicate
  // ISR observations and real contact bounce. The first reversed cycle counts.
  encoder.reset(3);
  const uint8_t captured[] = {2,2,0,1,1,3,2,0,2,0,1,1,3,2,2,3,2,0,1,3,
                             1,0,2,0,2,3,1,0,0,0,1,0,2,3,1,1,0,0,2,3};
  for (unsigned i = 0; i < sizeof(captured); ++i) {
    const int expected = i == 5 || i == 12 || i == 19 ? -1 :
                         i == 25 || i == 33 || i == 39 ? 1 : 0;
    assert(encoder.update(captured[i]) == expected);
  }

  // An invalid simultaneous A/B change cancels partial motion, then re-arms.
  assert(feed(encoder, {0,1,3}) == 0);
  assert(feed(encoder, {1,0,2,3}) == 1);
  assert(feed(encoder, {1,2,3}) == 0);
  assert(feed(encoder, {2,0,1,3}) == -1);

  // Configure any resting phase independently of the initial GPIO sample.
  const uint8_t forward[] = {3,1,0,2};
  for (unsigned phase = 0; phase < 4; ++phase) {
    encoder.reset(forward[phase], forward[phase]);
    for (unsigned cycle = 0; cycle < 50; ++cycle) {
      for (unsigned step = 1; step <= 4; ++step)
        assert(encoder.update(forward[(phase + step) % 4]) == (step == 4 ? 1 : 0));
      for (unsigned step = 1; step <= 4; ++step)
        assert(encoder.update(forward[(phase + 4 - step) % 4]) == (step == 4 ? -1 : 0));
    }
  }

  // The recurrence trace booted at 00 but mechanical clicks ended at 11.
  // Learning 00 reproduces the first-reversal skip; configured 11 avoids it.
  encoder.reset(0, 0);
  assert(feed(encoder, {2,3}) == 0);
  assert(feed(encoder, {2,0,1,3}) == 0); // Reproduces the old swallowed reverse.
  encoder.reset(0);
  assert(feed(encoder, {2,3}) == 0); // Initial partial movement only re-arms.
  assert(feed(encoder, {2,0,1}) == 0);
  assert(encoder.update(3) == -1);   // First reverse click now counts, at 11.
  assert(feed(encoder, {1,0,2}) == 0);
  assert(encoder.update(3) == 1);

  // Exact recurrence capture (events 913..976): the old boot-learned 00 phase
  // dropped the first complete reverse cycle, despite no missed A/B edges.
  const uint8_t recurrence[] = {
    2,0,1,3,2,0,1,3,2,3,2,0,1,1,0,1,3,2,0,0,0,1,0,1,0,1,0,1,0,1,0,1,
    0,1,0,1,3,2,3,2,3,2,2,2,3,2,3,1,0,2,3,1,0,0,0,2,2,3,3,1,0,0,2,3
  };
  encoder.reset(3);
  for (unsigned i = 0; i < sizeof(recurrence); ++i) {
    const int expected = i == 3 || i == 7 || i == 16 || i == 36 ? -1 :
                         i == 50 || i == 57 || i == 63 ? 1 : 0;
    assert(encoder.update(recurrence[i]) == expected);
  }

  // Reset between any two electrical edges, then reverse repeatedly at rest.
  for (unsigned initial = 0; initial < 4; ++initial) {
    for (unsigned direction = 0; direction < 2; ++direction) {
      unsigned at = initial;
      encoder.reset(forward[at], 3);
      while (at) {
        at = (at + (direction ? 3 : 1)) % 4;
        assert(encoder.update(forward[at]) == 0);
      }
      for (unsigned repeat = 0; repeat < 20; ++repeat) {
        assert(feed(encoder, {2,0,1,3}) == -1);
        assert(feed(encoder, {1,0,2,3}) == 1);
      }
    }
  }
  std::cout << "PASS: fixed detent phase, startup between clicks, actual recurrence replay, first reversals, bounce/invalid transitions\n";
}
