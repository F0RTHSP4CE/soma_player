#pragma once
#include <ArduinoJson.h>
#include "StationPresets.h"

namespace player {
struct SongText {
  char title[kTitleBytes] = {};
  char artist[kArtistBytes] = {};
};
inline SongText parseStreamSong(const char *text) {
  SongText song;
  const char *separator = std::strstr(text, " - ");
  if (!separator) { copyText(song.title, text); return song; }
  copyText(song.artist, text);
  const size_t artistBytes = size_t(separator - text);
  if (artistBytes < sizeof(song.artist)) song.artist[artistBytes] = 0;
  copyText(song.title, separator + 3);
  return song;
}
// The station identity is part of the contract: never mislabel another feed's
// song, and never replace songs[0] with an older history item when it is empty.
inline bool parseCurrentSong(JsonVariantConst root, int station, SongText &out) {
  if (station < 0 || station >= kStationCount || !root["id"].is<const char *>() ||
      std::strcmp(root["id"].as<const char *>(), kStations[station].id)) return false;
  const JsonVariantConst song = root["songs"][0];
  if (!song.is<JsonObjectConst>() ||
      !(song["title"].is<const char *>() || song["artist"].is<const char *>())) return false;
  SongText result;
  copyText(result.title, song["title"] | "");
  copyText(result.artist, song["artist"] | "");
  if (!result.title[0] && !result.artist[0]) return false;
  out = result;
  return true;
}
}
