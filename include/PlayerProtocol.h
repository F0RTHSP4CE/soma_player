#pragma once
#include "StationPresets.h"
#include "VolumeAcceleration.h"
#include <cstdint>

namespace player {
constexpr int kMinBrightness = 5, kMaxBrightness = 100;
constexpr bool validBrightness(int value) { return value >= kMinBrightness && value <= kMaxBrightness; }

// Four bars, with zero reserved for disconnected/unknown signal strength.
inline unsigned wifiSignalBars(bool connected, int rssi) {
  if (!connected || rssi <= -127 || rssi >= 0) return 0;
  return rssi >= -60 ? 4 : rssi >= -70 ? 3 : rssi >= -80 ? 2 : 1;
}
inline bool acceptsTrackResponse(int station, uint32_t request, bool tuning,
                                 int current, int candidate, uint32_t expected) {
  if (station < 0 || station >= kStationCount) return false;
  return request == 0 ? station == current :
         tuning && expected != 0 && request == expected && station == candidate;
}
// Newline framing shared by both MCUs. Drop an oversized frame through newline.
class LineReader {
 public:
  bool push(char c) {
    if (c == '\n') {
      const bool ready = !discard_ && length_ != 0;
      text_[length_] = 0;
      length_ = 0;
      discard_ = false;
      return ready;
    }
    if (c == '\r') return false;
    if (c == '\0') { discard_ = true; return false; }
    if (!discard_) {
      if (length_ + 2 < sizeof(text_)) text_[length_++] = c;
      else discard_ = true;
    }
    return false;
  }
  const char *text() const { return text_; }
 private:
  char text_[kLineBytes] = {};
  size_t length_ = 0;
  bool discard_ = false;
};

constexpr unsigned long kTuningTimeoutMs = 10000;
struct UiControls {
  bool tuning = false;
  int candidate = kStartupStation;
  int desiredVolume = kStartupVolume;
  unsigned long lastActivity = 0;
  void enter(int current, unsigned long now) { tuning = true; candidate = current; lastActivity = now; }
  void turn(int detents, unsigned long now) {
    lastActivity = now;
    if (tuning) candidate = ((candidate + detents) % kStationCount + kStationCount) % kStationCount;
    else {
      desiredVolume += detents;
      if (desiredVolume < 0) desiredVolume = 0;
      if (desiredVolume > 100) desiredVolume = 100;
    }
  }
  void turnDetent(int direction, uint32_t timestampUs, unsigned long now, VolumeAcceleration &acceleration) {
    if (tuning) acceleration.reset();
    turn(tuning ? direction : acceleration.apply(direction, timestampUs), now);
  }
  bool expire(unsigned long now) {
    if (!tuning || static_cast<unsigned long>(now - lastActivity) < kTuningTimeoutMs) return false;
    tuning = false;
    return true;
  }
};
}
