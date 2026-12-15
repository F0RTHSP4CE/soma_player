#include "WebPanel.h"

#include <ArduinoJson.h>
#include <WiFi.h>
#include <esp_http_server.h>
#include "EqualizerProtocol.h"
#include "PlaybackControls.h"
#include "PlayerProtocol.h"
#include "Runtime.h"
#include "StationDescriptions.generated.h"
#include "WifiConsole.h"

namespace {
struct WebAsset {
  const char *path;
  const char *type;
  const char *data;
  size_t size;
};
// The build script puts the table and file contents in mapped flash.
extern "C" const WebAsset soma_web_assets[];
static_assert(sizeof(WebAsset) == 16, "Web asset table uses four 32-bit words");

using namespace player;
bool audioReady = false;
constexpr char kJson[] = "application/json";

struct RequestBody {
  const char *next;
  const char *end;

  int read() { return next == end ? -1 : static_cast<unsigned char>(*next++); }

  bool complete() {
    // ArduinoJson stops after the first object. Only whitespace may follow it.
    while (next != end && *next && strchr(" \t\r\n", *next)) ++next;
    return next == end;
  }
};

esp_err_t sendJson(httpd_req_t *request, const JsonDocument &doc, const char *status = "200 OK") {
  String body;
  if (doc.overflowed() || !body.reserve(measureJson(doc) + 1)) return httpd_resp_send_500(request);
  serializeJson(doc, body);
  httpd_resp_set_status(request, status);
  httpd_resp_set_type(request, kJson);
  httpd_resp_set_hdr(request, "Cache-Control", "no-store");
  return httpd_resp_send(request, body.c_str(), body.length());
}

esp_err_t apiError(httpd_req_t *request, const char *status, const char *message) {
  StaticJsonDocument<64> doc;
  doc["error"] = message;
  return sendJson(request, doc, status);
}

bool validHost(httpd_req_t *request) {
  // The documented URL uses the device IP. Reject requests addressed to other
  // names, including browser requests whose DNS name was rebound to this IP.
  char host[24];
  if (httpd_req_get_hdr_value_str(request, "Host", host, sizeof(host)) != ESP_OK) return false;
  const IPAddress ip = WiFi.localIP();
  if (!uint32_t(ip)) return false;
  const String address = ip.toString();
  return address == host || address + ":80" == host;
}

esp_err_t respondState(httpd_req_t *request) {
  const auto state = getPlayback();
  const auto track = getTrack(state.station);
  const bool online = WiFi.status() == WL_CONNECTED;
  StaticJsonDocument<512> doc;
  doc["station"] = kStations[state.station].id;
  doc["name"] = kStations[state.station].name;
  doc["description"] = kStationDescriptions[state.station];
  doc["volume"] = state.volume;
  doc["status"] = statusName(audioReady ? state.status : PlaybackStatus::Error);
  doc["signal"] = online ? wifiSignalBars(true, WiFi.RSSI()) : 0;
  doc["metadata"] = metadataStatus(track, online, track.available ? millis() - track.fetchedAt : 0);
  doc["title"] = track.available ? track.title : "";
  doc["artist"] = track.available ? track.artist : "";
  writeEqualizer(doc, state.equalizer);
  return sendJson(request, doc);
}

esp_err_t getState(httpd_req_t *request) {
  if (!validHost(request)) return httpd_resp_send_404(request);
  return respondState(request);
}

esp_err_t listStations(httpd_req_t *request) {
  if (!validHost(request)) return httpd_resp_send_404(request);
  DynamicJsonDocument doc(JSON_ARRAY_SIZE(kStationCount) + kStationCount * JSON_OBJECT_SIZE(3));
  for (int i = 0; i < kStationCount; ++i) {
    auto item = doc.createNestedObject();
    item["id"] = kStations[i].id;
    item["name"] = kStations[i].name;
    item["description"] = kStationDescriptions[i];
  }
  return sendJson(request, doc);
}

esp_err_t updateState(httpd_req_t *request) {
  if (!validHost(request)) return httpd_resp_send_404(request);
  char type[40];
  if (httpd_req_get_hdr_value_str(request, "Content-Type", type, sizeof(type)) != ESP_OK ||
      strcmp(type, kJson)) {
    return apiError(request, "415 Unsupported Media Type", "Send application/json.");
  }
  // Cross-origin browser requests with this content type require a preflight.
  // The server exposes no CORS routes or headers.
  char body[128];
  if (request->content_len == 0 || request->content_len > sizeof(body))
    return apiError(request, "400 Bad Request", "Invalid request length.");
  size_t received = 0;
  while (received < request->content_len) {
    const int count = httpd_req_recv(request, body + received, request->content_len - received);
    if (count <= 0) return ESP_FAIL;
    received += count;
  }
  StaticJsonDocument<192> doc;
  RequestBody input{body, body + received};
  if (deserializeJson(doc, input, DeserializationOption::NestingLimit(2)) ||
      !doc.is<JsonObject>() || !input.complete()) {
    return apiError(request, "400 Bad Request", "Invalid JSON.");
  }
  if (doc.size() == 1 && doc.containsKey("station")) {
    const auto id = doc["station"].as<JsonString>();
    const int station = !id.isNull() && id.size() == strlen(id.c_str()) ? stationIndex(id.c_str()) : -1;
    if (station < 0) return apiError(request, "400 Bad Request", "Unknown station.");
    setStation(station);
  } else if (doc.size() == 1 && doc.containsKey("volume")) {
    const int volume = doc["volume"] | -1;
    if (!doc["volume"].is<int>() || volume < 0 || volume > 100)
      return apiError(request, "400 Bad Request", "Volume must be an integer from 0 to 100.");
    setVolume(volume);
  } else if (doc.size() == 1 && doc.containsKey("eq")) {
    EqualizerSettings settings;
    if (!readEqualizer(doc["eq"], settings))
      return apiError(request, "400 Bad Request", "EQ requires three integers from -12 to 12 dB.");
    if (!setEqualizer(settings))
      return apiError(request, "500 Internal Server Error", "Could not save equalizer settings.");
  } else if (doc.size() == 2 && doc["band"].is<int>() && doc["db"].is<int>()) {
    const int band = doc["band"].as<int>(), db = doc["db"].as<int>();
    if (band < 0 || band >= EqualizerSettings::kBands || !EqualizerSettings::validDb(db))
      return apiError(request, "400 Bad Request", "Invalid equalizer band or gain.");
    if (!setEqualizerBand(band, db))
      return apiError(request, "500 Internal Server Error", "Could not save equalizer settings.");
  } else {
    return apiError(request, "400 Bad Request", "Invalid control request.");
  }
  return respondState(request);
}

esp_err_t serveAsset(httpd_req_t *request) {
  if (!validHost(request)) return httpd_resp_send_404(request);
  const size_t pathLength = strcspn(request->uri, "?");
  for (const WebAsset *asset = soma_web_assets; asset->path; ++asset) {
    if (strlen(asset->path) != pathLength || strncmp(request->uri, asset->path, pathLength)) continue;
    httpd_resp_set_type(request, asset->type);
    httpd_resp_set_hdr(request, "Cache-Control", "no-cache");
    httpd_resp_set_hdr(request, "X-Content-Type-Options", "nosniff");
    if (pathLength == 1) {
      httpd_resp_set_hdr(request, "Content-Security-Policy",
                        "default-src 'self'; style-src 'self'; object-src 'none'; "
                        "base-uri 'none'; frame-ancestors 'none'");
    }
    return httpd_resp_send(request, asset->data, asset->size);
  }
  return httpd_resp_send_404(request);
}
}

namespace player {
void startWebPanel(bool audioTaskReady) {
  audioReady = audioTaskReady;
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.server_port = 80;
  config.core_id = 0;
  config.task_priority = tskIDLE_PRIORITY + 1;
  config.stack_size = 6144;
  config.max_open_sockets = 5;
  config.lru_purge_enable = true;
  config.recv_wait_timeout = 2;
  config.send_wait_timeout = 2;
  config.uri_match_fn = httpd_uri_match_wildcard;
  httpd_handle_t server = nullptr;
  if (httpd_start(&server, &config) != ESP_OK) {
    wifiLog().println("[web] Could not start HTTP on port 80.");
    return;
  }
  const httpd_uri_t routes[] = {
    {"/api/state", HTTP_GET, getState},
    {"/api/state", HTTP_POST, updateState},
    {"/api/stations", HTTP_GET, listStations},
    {"/*", HTTP_GET, serveAsset},
  };
  for (const auto &route : routes) {
    if (httpd_register_uri_handler(server, &route) != ESP_OK) {
      httpd_stop(server);
      wifiLog().println("[web] Could not register HTTP routes.");
      return;
    }
  }
}
}
