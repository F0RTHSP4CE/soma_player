#pragma once
#include "KnobLedAnimation.h"

class KnobLeds {
 public:
  bool begin();
  void setState(const knobled::State &state) { state_ = state; }
  void update(uint32_t now);
 private:
  bool ready_ = false;
  uint16_t zero_ = 0, one_ = 0;
  uint32_t phaseMs_ = 0, lastTick_ = 0, lastFrame_ = 0;
  knobled::State state_;
  knobled::Frame displayed_{};
  alignas(4) uint16_t slots_[knobled::kSlots] = {};
};

struct KnobLedStatus {
  uint32_t magic, ready, frames, completed, errors, timerHz, periodTicks, rgb, lastFrameMs;
  uint32_t mode, pixels[knobled::kCount];
};
extern "C" { extern volatile KnobLedStatus knobLedStatus; }
