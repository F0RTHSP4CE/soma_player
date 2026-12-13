#pragma once
#include <cstdint>

// Applied only to complete volume detents, using their ISR timestamps. Reset on
// mode changes; the first detent and the first reversed detent always stay precise.
class VolumeAcceleration {
 public:
  void reset() { havePrevious_ = false; }
  int apply(int direction, uint32_t micros) {
    if (!direction) return 0;
    const int sign = direction > 0 ? 1 : -1;
    int step = 1;
    if (havePrevious_ && sign == previousDirection_) {
      const uint32_t interval = micros - previousAt_;
      step = interval <= 35000 ? 10 : interval <= 75000 ? 5 : interval <= 150000 ? 3 : 1;
    }
    previousAt_ = micros; previousDirection_ = sign; havePrevious_ = true;
    return sign * step;
  }
 private:
  uint32_t previousAt_ = 0;
  int previousDirection_ = 0;
  bool havePrevious_ = false;
};
