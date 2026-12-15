#pragma once

#include <cstdint>

namespace player {
struct EqualizerSettings {
  static constexpr int kBands = 3;
  static constexpr int kMinDb = -12;
  static constexpr int kMaxDb = 12;

  static bool validDb(int value) { return value >= kMinDb && value <= kMaxDb; }

  int8_t db[kBands] = {};
  bool flat() const { return db[0] == 0 && db[1] == 0 && db[2] == 0; }
  bool operator==(const EqualizerSettings &other) const {
    return db[0] == other.db[0] && db[1] == other.db[1] && db[2] == other.db[2];
  }
  bool operator!=(const EqualizerSettings &other) const { return !(*this == other); }
};
}
