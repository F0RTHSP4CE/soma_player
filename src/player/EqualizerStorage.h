#pragma once

#include "EqualizerSettings.h"

namespace player {
constexpr char kEqualizerStorageKey[] = "eq";

template <typename Storage>
EqualizerSettings restoreEqualizer(Storage &storage) {
  EqualizerSettings settings;
  if (storage.getBytes(kEqualizerStorageKey, settings.db, sizeof(settings.db)) != sizeof(settings.db)) return {};
  for (int db : settings.db) {
    if (!EqualizerSettings::validDb(db)) return {};
  }
  return settings;
}

template <typename Storage>
bool saveEqualizer(Storage &storage, const EqualizerSettings &settings) {
  return storage.putBytes(kEqualizerStorageKey, settings.db, sizeof(settings.db)) == sizeof(settings.db);
}
}
