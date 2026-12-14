#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include "EqualizerSettings.h"
#include "StationPresets.h"
#include "TrackMetadata.h"

namespace player {
enum class PlaybackStatus { Starting, Wifi, WifiSetup, Connecting, Buffering, Playing, Retry, Credentials, Error };
struct PlaybackState {
  int station = kStartupStation;
  int volume = kStartupVolume;
  EqualizerSettings equalizer;
  PlaybackStatus status = PlaybackStatus::Starting;
  bool wifi = false;
  uint32_t revision = 1;
};
struct Track : SongText {
  uint32_t fetchedAt = 0, attemptedAt = 0, revision = 0;
  bool available = false, loading = false, failed = false, attempted = false;
  bool fromStream = false;
};
struct Preview { int station = -1; uint32_t request = 0, touchedAt = 0; };
extern portMUX_TYPE stateMux;
extern PlaybackState playback;
extern Track tracks[kStationCount];
extern Preview preview;
extern int streamMetadataStation;
inline bool hasStreamMetadata(int station) {
  portENTER_CRITICAL(&stateMux); const bool value = streamMetadataStation == station; portEXIT_CRITICAL(&stateMux); return value;
}
inline PlaybackState getPlayback() {
  portENTER_CRITICAL(&stateMux); const auto value = playback; portEXIT_CRITICAL(&stateMux); return value;
}
inline Track getTrack(int station) {
  portENTER_CRITICAL(&stateMux); const auto value = tracks[station]; portEXIT_CRITICAL(&stateMux); return value;
}
inline Preview getPreview() {
  portENTER_CRITICAL(&stateMux); const auto value = preview; portEXIT_CRITICAL(&stateMux); return value;
}
inline void setStatus(PlaybackStatus status, bool wifi, int expectedStation = -1) {
  portENTER_CRITICAL(&stateMux);
  if ((expectedStation < 0 || playback.station == expectedStation) &&
      (playback.status != status || playback.wifi != wifi)) {
    playback.status = status; playback.wifi = wifi; ++playback.revision;
  }
  portEXIT_CRITICAL(&stateMux);
}
void metadataTask(void *);
}
