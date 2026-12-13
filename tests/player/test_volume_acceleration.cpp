#include "VolumeAcceleration.h"
#include "EncoderEvents.h"
#include "PlayerProtocol.h"
#include <cassert>
#include <iostream>
#include <thread>

int main() {
  VolumeAcceleration acceleration;
  assert(acceleration.apply(1, 0) == 1);
  assert(acceleration.apply(1, 200000) == 1);
  assert(acceleration.apply(1, 350000) == 3);
  assert(acceleration.apply(1, 425000) == 5);
  assert(acceleration.apply(1, 460000) == 10);
  assert(acceleration.apply(1, 495001) == 5);
  assert(acceleration.apply(1, 570002) == 3);
  assert(acceleration.apply(1, 720003) == 1);
  assert(acceleration.apply(-1, 720004) == -1); // Never accelerate the first reverse.
  assert(acceleration.apply(-1, 730004) == -10);
  assert(acceleration.apply(-1, 1000000) == -1); // Pause restores precision.
  acceleration.reset();
  assert(acceleration.apply(1, UINT32_MAX - 10000) == 1);
  assert(acceleration.apply(0, 0) == 0);
  assert(acceleration.apply(1, 5000) == 10); // Micros wrap is safe.

  player::UiControls controls;
  controls.desiredVolume = 98; acceleration.reset();
  controls.turnDetent(1, 0, 0, acceleration); assert(controls.desiredVolume == 99);
  controls.turnDetent(1, 30000, 30, acceleration); assert(controls.desiredVolume == 100);
  controls.turnDetent(-1, 31000, 31, acceleration); assert(controls.desiredVolume == 99);
  controls.desiredVolume = 2; acceleration.reset();
  controls.turnDetent(-1, 1000000, 1000, acceleration);
  controls.turnDetent(-1, 1010000, 1010, acceleration);
  assert(controls.desiredVolume == 0);
  controls.turnDetent(1, 1011000, 1011, acceleration); assert(controls.desiredVolume == 1);

  controls.enter(0, 2000);
  for (unsigned i = 0; i < 100; ++i) {
    controls.turnDetent(1, 2000000 + i * 1000, 2000 + i, acceleration);
    assert(controls.candidate == int((i + 1) % player::kStationCount));
    assert(controls.desiredVolume == 1);
  }
  controls.turnDetent(-1, 2100000, 2100, acceleration);
  assert(controls.candidate == 99 % player::kStationCount);
  controls.tuning = false;
  controls.turnDetent(1, 2101000, 2101, acceleration);
  assert(controls.desiredVolume == 2); // Tuning speed does not carry into volume.

  EncoderEvents queue;
  EncoderEvent event{};
  assert(!queue.pop(event));
  for (unsigned round = 0; round < 3; ++round) {
    for (uint32_t i = 0; i < EncoderEvents::kCapacity; ++i) assert(queue.push({i * 1000, i & 1 ? -1 : 1}));
    assert(!queue.push({99999, 1}));
    for (uint32_t i = 0; i < EncoderEvents::kCapacity; ++i) {
      assert(queue.pop(event));
      assert(event.micros == i * 1000 && event.detent == (i & 1 ? -1 : 1));
    }
    assert(!queue.pop(event));
  }
  // A renderer stall must not merge reversals or replace input times with drain time.
  acceleration.reset(); controls.desiredVolume = 10;
  assert(queue.push({1000, 1}) && queue.push({101000, 1}) && queue.push({131000, 1}) && queue.push({132000, -1}));
  while (queue.pop(event)) controls.turnDetent(event.detent, event.micros, 5000, acceleration);
  assert(controls.desiredVolume == 23); // +1, +3, +10, -1, despite one batch.

  std::thread producer([&queue] {
    for (uint32_t i = 0; i < 50000; ++i)
      while (!queue.push({i * 1000, i & 1 ? -1 : 1})) std::this_thread::yield();
  });
  for (uint32_t i = 0; i < 50000; ++i) {
    while (!queue.pop(event)) std::this_thread::yield();
    assert(event.micros == i * 1000 && event.detent == (i & 1 ? -1 : 1));
  }
  producer.join(); assert(!queue.pop(event));
  std::cout << "PASS: volume speed thresholds, precise reversals, clamps, rollover, unaccelerated tuning, timestamped batches, SPSC order\n";
}
