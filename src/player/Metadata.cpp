#include "Runtime.h"
#include "WifiConsole.h"
#include "SomaFmCa.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <time.h>

namespace player {
namespace {
// Bound both transfer size and parser memory. Only first-song fields are retained.
constexpr size_t kBodyLimit = 16384;
class LimitedBody : public Stream {
 public:
  size_t write(uint8_t byte) override { return write(&byte, 1); }
  size_t write(const uint8_t *data, size_t count) override {
    if (body.length() + count > kBodyLimit) return 0;
    return body.concat(reinterpret_cast<const char *>(data), count) ? count : 0;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
  String body;
};

bool fetchTrack(int station, Track &out) {
  WiFiClientSecure tls;
  tls.setCACert(kSomaFmRootCa);
  tls.setHandshakeTimeout(5);
  HTTPClient http;
  char url[128];
  snprintf(url, sizeof(url), "https://somafm.com/songs/%s.json", kStations[station].id);
  if (!http.begin(tls, url)) return false;
  http.setConnectTimeout(3000);
  http.setTimeout(4000);
  http.useHTTP10(true);
  http.setReuse(false);
  http.setUserAgent("SomaPlayer/0.2");
  const int status = http.GET();
  bool success = false;
  if (status == HTTP_CODE_OK && http.getSize() <= int(kBodyLimit)) {
    LimitedBody response;
    response.body.reserve(4096);
    if (http.writeToStream(&response) >= 0) {
      // Filter drops album/art and other fields, but the bounded document still
      // validates the complete response before using songs[0].
      StaticJsonDocument<256> filter;
      filter["id"] = true;
      filter["songs"][0]["title"] = true;
      filter["songs"][0]["artist"] = true;
      DynamicJsonDocument document(8192);
      const auto error = deserializeJson(document, response.body,
                                        DeserializationOption::Filter(filter),
                                        DeserializationOption::NestingLimit(6));
      if (!error) success = parseCurrentSong(document.as<JsonVariantConst>(), station, out);
      if (!success) wifiLog().printf("[metadata] %s: invalid/empty feed (%s)\r\n",
                                 kStations[station].id, error.c_str());
    }
  } else {
    wifiLog().printf("[metadata] %s: HTTP=%d, length=%d\r\n",
                  kStations[station].id, status, http.getSize());
  }
  http.end();
  return success;
}

bool due(int station, uint32_t now) {
  if (hasStreamMetadata(station)) return false;
  const auto track = getTrack(station);
  return !track.attempted || now - track.attemptedAt >=
         (track.failed ? 30000U : kMetadataRefreshMs);
}
}

void metadataTask(void *) {
  uint32_t lastClockLog = 0;
  for (;;) {
    // Certificate validation needs real UTC time. Never fall back to insecure TLS.
    if (wifiSetupActive()) { vTaskDelay(pdMS_TO_TICKS(100)); continue; }
    if (WiFi.status() != WL_CONNECTED || time(nullptr) < 1704067200) {
      if (WiFi.status() == WL_CONNECTED && millis() - lastClockLog >= 15000) {
        lastClockLog = millis();
        wifiLog().println("[metadata] Waiting for SNTP time for HTTPS certificate validation.");
      }
      vTaskDelay(pdMS_TO_TICKS(200));
      continue;
    }
    const auto state = getPlayback();
    const auto candidate = getPreview();
    const uint32_t now = millis();
    // Stream metadata owns the playing station once available. JSON remains
    // available for previews and streams without usable ICY song information.
    int station = due(state.station, now) ? state.station : -1;
    if (station < 0 && candidate.station >= 0 && due(candidate.station, now)) station = candidate.station;
    if (station < 0) { vTaskDelay(pdMS_TO_TICKS(100)); continue; }
    Track track;
    portENTER_CRITICAL(&stateMux);
    const bool streamOwned = streamMetadataStation == station;
    if (!streamOwned) {
      track = tracks[station]; track.loading = true; track.attempted = true; track.attemptedAt = now;
      tracks[station] = track;
    }
    portEXIT_CRITICAL(&stateMux);
    if (streamOwned) continue;
    const uint32_t requestedRevision = track.revision;
    const bool success = fetchTrack(station, track);
    track.loading = false; track.failed = !success; ++track.revision;
    if (success) { track.available = true; track.fetchedAt = millis(); track.fromStream = false; }
    portENTER_CRITICAL(&stateMux);
    // An HTTPS response started before an ICY marker arrived must not replace it.
    if (streamMetadataStation != station && tracks[station].revision == requestedRevision) tracks[station] = track;
    portEXIT_CRITICAL(&stateMux);
    // Late results only update this station's cache. UART routing checks the
    // current preview station/request and cannot retune or mislabel another one.
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}
}
