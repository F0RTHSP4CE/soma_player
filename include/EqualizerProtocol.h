#pragma once

#include <ArduinoJson.h>
#include "EqualizerSettings.h"

namespace player {
inline bool readEqualizer(JsonVariantConst value, EqualizerSettings &settings) {
  const auto bands = value.as<JsonArrayConst>();
  if (bands.size() != EqualizerSettings::kBands) return false;
  EqualizerSettings decoded;
  for (int band = 0; band < EqualizerSettings::kBands; ++band) {
    if (!bands[band].is<int>() || !EqualizerSettings::validDb(bands[band].as<int>())) return false;
    decoded.db[band] = bands[band].as<int>();
  }
  settings = decoded;
  return true;
}

inline void writeEqualizer(JsonDocument &document, EqualizerSettings settings) {
  auto bands = document.createNestedArray("eq");
  for (int db : settings.db) bands.add(db);
}
}
