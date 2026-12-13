#pragma once
#include <cstdint>

// Advance only after I2S accepts a stereo frame, never on a decoder retry.
class PcmFadeIn {
 public:
  void start(uint32_t frames) { total_ = frames; position_ = 0; }
  uint32_t gain() const {
    return position_ < total_ ? uint32_t(uint64_t(position_) * 65536 / total_) : 65536;
  }
  void advance() { if (position_ < total_) ++position_; }
  static int16_t apply(int16_t sample, uint32_t gain) {
    return int16_t(int32_t(sample) * int32_t(gain) / 65536);
  }
 private:
  uint32_t total_ = 0, position_ = 0;
};
