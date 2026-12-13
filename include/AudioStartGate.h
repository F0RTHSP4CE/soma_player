#pragma once
#include <cstddef>
#include <cstdint>

namespace player {
// 128 kbps MP3: 48 KiB is about 3.1 seconds; no initial packet may escape early.
class AudioStartGate {
 public:
  static constexpr size_t kCapacity = 64 * 1024;
  static constexpr size_t kStartBytes = 48 * 1024;
  static constexpr size_t kLowBytes = 8 * 1024;
  static constexpr size_t kWarmReserveBytes = 32 * 1024;
  static constexpr uint32_t kTimeoutMs = 12000;
  void reset(uint32_t now) { phase_ = Phase::Filling; startedAt_ = now; }
  bool filling() const { return phase_ == Phase::Filling; }
  bool warming() const { return phase_ == Phase::Warming; }
  bool playing() const { return phase_ == Phase::Playing; }
  bool readyToWarm(size_t bytes) const { return filling() && bytes >= kStartBytes; }
  void startWarmup(uint32_t frames, uint32_t now) {
    phase_ = Phase::Warming; firstFrame_ = frames; startedAt_ = now;
  }
  bool readyToPlay(size_t bytes, uint32_t frames, uint32_t sampleRate) const {
    return warming() && sampleRate >= 8000 && bytes >= kWarmReserveBytes &&
           uint32_t(frames - firstFrame_) >= sampleRate / 5;  // 200 ms decoded PCM.
  }
  void markPlaying() { phase_ = Phase::Playing; }
  bool needsRefill(size_t bytes) const { return !filling() && bytes < kLowBytes; }
  bool timedOut(uint32_t now) const { return !playing() && uint32_t(now - startedAt_) >= kTimeoutMs; }
 private:
  enum class Phase { Filling, Warming, Playing };
  Phase phase_ = Phase::Filling;
  uint32_t startedAt_ = 0, firstFrame_ = 0;
};
}
