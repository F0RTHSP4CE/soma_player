#pragma once
#include <cstdint>
struct EncoderTraceEvent {
  uint32_t micros;
  uint8_t state;
  int8_t detent;
  uint8_t changed, reserved;
};
struct EncoderTrace {
  uint32_t magic, version, count, restingState, invalid, positive, negative;
  int32_t appliedNet;
  EncoderTraceEvent events[256];
};
static_assert(sizeof(EncoderTrace) == 2080, "SWD encoder trace layout");
