#include "PlaybackControls.h"

#include <Preferences.h>
#include <mutex>
#include "EqualizerStorage.h"
#include "PlayerProtocol.h"
#include "Runtime.h"
#include "WifiConsole.h"

namespace player {
namespace {
Preferences storage;
// Serialize flash writes and EQ read-modify-write across UART and HTTP.
std::mutex settingsMutex;
bool storageReady = false;
int savedStation = -1;
constexpr char kBrightnessKey[] = "brightness";
int displayBrightness = kMaxBrightness;

bool applyEqualizer(const EqualizerSettings &current, const EqualizerSettings &settings) {
  if (current == settings) return true;
  if (!storageReady || !saveEqualizer(storage, settings)) {
    wifiLog().println("[settings] Could not save EQ settings.");
    return false;
  }
  portENTER_CRITICAL(&stateMux);
  playback.equalizer = settings;
  ++playback.revision;
  portEXIT_CRITICAL(&stateMux);
  return true;
}
}

void restorePlaybackSettings() {
  storageReady = storage.begin("somaplayer", false);
  if (!storageReady) {
    wifiLog().println("[settings] Playback storage unavailable. Using startup settings.");
    return;
  }
  playback.equalizer = restoreEqualizer(storage);
  const int brightness = storage.getUChar(kBrightnessKey, kMaxBrightness);
  if (validBrightness(brightness)) displayBrightness = brightness;
  if (storage.getType("station") != PT_STR) return;
  const String id = storage.getString("station", "");
  savedStation = stationIndex(id.c_str());
  if (savedStation >= 0) playback.station = savedStation;
}

void setStation(int station, bool clearPreview) {
  const std::lock_guard<std::mutex> lock(settingsMutex);
  portENTER_CRITICAL(&stateMux);
  if (playback.station != station) {
    playback.station = station;
    playback.status = playback.wifi ? PlaybackStatus::Connecting : PlaybackStatus::Wifi;
    ++playback.revision;
  }
  if (clearPreview) preview.station = -1;
  portEXIT_CRITICAL(&stateMux);

  if (!storageReady || station == savedStation) return;
  // Store the stable station ID so catalog reordering cannot change the preset.
  const char *id = kStations[station].id;
  if (storage.putString("station", id) == strlen(id) && storage.getString("station", "") == id) {
    savedStation = station;
  } else {
    wifiLog().println("[settings] Could not save station; playback remains available.");
  }
}

void setVolume(int volume) {
  portENTER_CRITICAL(&stateMux);
  if (playback.volume != volume) {
    playback.volume = volume;
    ++playback.revision;
  }
  portEXIT_CRITICAL(&stateMux);
}

bool setEqualizer(const EqualizerSettings &settings) {
  const std::lock_guard<std::mutex> lock(settingsMutex);
  return applyEqualizer(getPlayback().equalizer, settings);
}

bool setEqualizerBand(int band, int db) {
  const std::lock_guard<std::mutex> lock(settingsMutex);
  const auto current = getPlayback().equalizer;
  auto settings = current;
  settings.db[band] = db;
  return applyEqualizer(current, settings);
}

int getDisplayBrightness() { return displayBrightness; }

bool setDisplayBrightness(int brightness) {
  const std::lock_guard<std::mutex> lock(settingsMutex);
  if (brightness == displayBrightness) return true;
  if (!storageReady || storage.putUChar(kBrightnessKey, brightness) != 1) {
    wifiLog().println("[settings] Could not save display brightness.");
    return false;
  }
  displayBrightness = brightness;
  portENTER_CRITICAL(&stateMux);
  ++playback.revision;
  portEXIT_CRITICAL(&stateMux);
  return true;
}
}
