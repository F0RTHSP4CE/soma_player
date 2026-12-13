#pragma once
#include <cstddef>
#include <cstring>

namespace player {
struct Station { const char *id; const char *name; };
#include "StationCatalog.generated.h"
constexpr int kStationCount = sizeof(kStations) / sizeof(kStations[0]);
constexpr int kStartupStation = 0;
constexpr int kStartupVolume = 10;
constexpr unsigned kProtocolVersion = 1;
constexpr size_t kLineBytes = 1024;  // Includes newline; text limits bound escaping.
constexpr size_t kTitleBytes = 81;
constexpr size_t kArtistBytes = 57;
constexpr unsigned kMetadataRefreshMs = 15000;
constexpr unsigned kMetadataStaleMs = 60000;

inline int stationIndex(const char *id) {
  if (!id) return -1;
  for (int i = 0; i < kStationCount; ++i) if (!std::strcmp(id, kStations[i].id)) return i;
  return -1;
}

// Copy bounded UTF-8 without leaving a truncated multibyte sequence at the end.
template <size_t N> void copyText(char (&out)[N], const char *text) {
  if (!text) text = "";
  size_t n = 0;
  while (text[n] && n + 1 < N) ++n;
  if (text[n]) while (n && (static_cast<unsigned char>(text[n]) & 0xC0) == 0x80) --n;
  std::memcpy(out, text, n);
  out[n] = 0;
}
}
