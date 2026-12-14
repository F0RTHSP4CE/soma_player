#include <Arduino.h>
#include <ArduinoJson.h>
#include <WiFi.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include "BufferedAudioSource.h"
#include "AudioStartGate.h"
#include <AudioGeneratorMP3.h>
#include <memory>
#include <cstring>
#include "HttpAudioSource.h"
#include "I2sAudioOutput.h"
#include "EqualizerProtocol.h"
#include "EqualizerStorage.h"
#include "PlayerProtocol.h"
#include "StationStreams.generated.h"
#include "Runtime.h"
#include "WifiConsole.h"
#include "StreamMetadata.h"
#include "DisplayUpdateBridge.h"
#if __has_include("wifi_credentials.h")
#include "wifi_credentials.h"
#else
#include "wifi_credentials.example.h"
#endif

namespace player {
portMUX_TYPE stateMux = portMUX_INITIALIZER_UNLOCKED;
PlaybackState playback;
Track tracks[kStationCount];
Preview preview;
int streamMetadataStation = -1;
}
using namespace player;
namespace {
HardwareSerial ui(1);
LineReader receiver;
uint32_t lastStateAt = 0;
bool tasksReady = false;
Preferences playbackStorage;
bool playbackStorageReady = false;
int savedStation = -1;
constexpr char kBrightnessKey[] = "brightness";
int displayBrightness = kMaxBrightness;

void restorePlaybackSettings() {
  playbackStorageReady = playbackStorage.begin("somaplayer", false);
  if (!playbackStorageReady) {
    wifiLog().println("[settings] Playback storage unavailable. Using startup settings.");
    return;
  }
  playback.equalizer = restoreEqualizer(playbackStorage);
  const int brightness = playbackStorage.getUChar(kBrightnessKey, kMaxBrightness);
  if (validBrightness(brightness)) displayBrightness = brightness;
  if (playbackStorage.getType("station") != PT_STR) return;
  const String id = playbackStorage.getString("station", "");
  savedStation = stationIndex(id.c_str());
  if (savedStation >= 0) playback.station = savedStation;
}

void rememberStation(int station) {
  if (!playbackStorageReady || station == savedStation) return;
  // Store the stable station ID so catalog reordering cannot change the preset.
  const char *id = kStations[station].id;
  if (playbackStorage.putString("station", id) == strlen(id) &&
      playbackStorage.getString("station", "") == id) {
    savedStation = station;
  } else {
    wifiLog().println("[settings] Could not save station; playback remains available.");
  }
}

const char *statusName(PlaybackStatus value) {
  switch (value) {
    case PlaybackStatus::Starting: return "starting";
    case PlaybackStatus::Wifi: return "wifi";
    case PlaybackStatus::WifiSetup: return "wifi_setup";
    case PlaybackStatus::Connecting: return "connecting";
    case PlaybackStatus::Buffering: return "buffering";
    case PlaybackStatus::Playing: return "playing";
    case PlaybackStatus::Retry: return "retry";
    case PlaybackStatus::Credentials: return "credentials";
    case PlaybackStatus::Error: return "error";
  }
  return "starting";
}

void send(JsonDocument &document) {
  if (measureJson(document) + 1 >= kLineBytes) {
    wifiLog().println("[UART] Oversized outgoing packet suppressed."); return;
  }
  serializeJson(document, ui); ui.write('\n');
}
void sendAck(uint32_t id, const char *error = nullptr) {
  StaticJsonDocument<256> doc;
  doc["v"] = kProtocolVersion; doc["type"] = error ? "error" : "ack"; doc["id"] = id;
  if (error) doc["reason"] = error;
  send(doc);
}
void sendState() {
  const auto state = getPlayback();
  StaticJsonDocument<512> doc;
  doc["v"] = kProtocolVersion; doc["type"] = "state"; doc["revision"] = state.revision;
  doc["station"] = kStations[state.station].id; doc["volume"] = state.volume;
  writeEqualizer(doc, state.equalizer);
  doc["brightness"] = displayBrightness;
  doc["status"] = tasksReady ? statusName(state.status) : "error"; doc["wifi"] = state.wifi;
  const bool online = WiFi.status() == WL_CONNECTED;
  if (state.wifi && online) doc["rssi"] = int(WiFi.RSSI());
  else doc["rssi"] = nullptr;
  if (online) {
    const String ssid = WiFi.SSID();
    if (ssid.length()) doc["ssid"] = ssid;
    const IPAddress ip = WiFi.localIP();
    if (uint32_t(ip)) doc["ip"] = ip.toString();
  }
  doc["mac"] = WiFi.macAddress();
  send(doc);
}
void sendTrack(int station, uint32_t request) {
  const auto track = getTrack(station);
  const uint32_t age = track.available ? millis() - track.fetchedAt : 0;
  const char *status = track.available ? (track.failed || !getPlayback().wifi || age >= kMetadataStaleMs ? "stale" : "fresh") :
                       track.failed ? "unavailable" : "loading";
  StaticJsonDocument<512> doc;
  doc["v"] = kProtocolVersion; doc["type"] = "track"; doc["id"] = request;
  doc["station"] = kStations[station].id; doc["metadata"] = status; doc["age"] = age;
  doc["title"] = track.title; doc["artist"] = track.artist;
  send(doc);
}
void handleLine(const char *line) {
  StaticJsonDocument<384> doc;
  if (deserializeJson(doc, line, DeserializationOption::NestingLimit(4)) ||
      doc["v"] != kProtocolVersion || !doc["type"].is<const char *>()) return;
  const char *type = doc["type"];
  if (!strcmp(type, "ping") && doc["seq"].is<uint32_t>()) {
    StaticJsonDocument<128> pong;
    pong["v"] = kProtocolVersion; pong["type"] = "pong"; pong["seq"] = doc["seq"].as<uint32_t>(); send(pong); return;
  }
  if (!doc["id"].is<uint32_t>() || !doc["id"].as<uint32_t>()) return;
  const uint32_t id = doc["id"];
  if (!strcmp(type, "get_state")) { sendState(); sendTrack(getPlayback().station, 0); return; }
  if (!strcmp(type, "volume")) {
    if (!doc["value"].is<int>() || doc["value"].as<int>() < 0 || doc["value"].as<int>() > 100) {
      sendAck(id, "invalid volume"); return;
    }
    portENTER_CRITICAL(&stateMux);
    if (playback.volume != doc["value"].as<int>()) { playback.volume = doc["value"].as<int>(); ++playback.revision; }
    portEXIT_CRITICAL(&stateMux);
  } else if (!strcmp(type, "set_brightness")) {
    const int brightness = doc["value"] | 0;
    if (!doc["value"].is<int>() || !validBrightness(brightness)) {
      sendAck(id, "invalid brightness"); return;
    }
    if (brightness != displayBrightness) {
      if (!playbackStorageReady || playbackStorage.putUChar(kBrightnessKey, brightness) != 1) {
        wifiLog().println("[settings] Could not save display brightness.");
        sendAck(id, "could not save brightness"); return;
      }
      displayBrightness = brightness;
      portENTER_CRITICAL(&stateMux);
      ++playback.revision;
      portEXIT_CRITICAL(&stateMux);
    }
  } else if (!strcmp(type, "set_eq")) {
    EqualizerSettings settings;
    if (!readEqualizer(doc["eq"], settings)) { sendAck(id, "invalid EQ settings"); return; }
    if (getPlayback().equalizer != settings) {
      if (!playbackStorageReady || !saveEqualizer(playbackStorage, settings)) {
        wifiLog().println("[settings] Could not save EQ settings.");
        sendAck(id, "could not save EQ settings");
        return;
      }
      portENTER_CRITICAL(&stateMux);
      playback.equalizer = settings;
      ++playback.revision;
      portEXIT_CRITICAL(&stateMux);
    }
  } else if (!strcmp(type, "select")) {
    const int station = stationIndex(doc["station"] | "");
    if (station < 0) { sendAck(id, "unknown station"); return; }
    portENTER_CRITICAL(&stateMux);
    if (playback.station != station) {
      playback.station = station; playback.status = playback.wifi ? PlaybackStatus::Connecting : PlaybackStatus::Wifi;
      ++playback.revision;
    }
    preview.station = -1;
    portEXIT_CRITICAL(&stateMux);
    rememberStation(station);
  } else if (!strcmp(type, "preview")) {
    const int station = stationIndex(doc["station"] | "");
    if (station < 0) { sendAck(id, "unknown station"); return; }
    portENTER_CRITICAL(&stateMux);
    preview.station = station; preview.request = id; preview.touchedAt = millis();
    portEXIT_CRITICAL(&stateMux);
    sendTrack(station, id); return;
  } else if (!strcmp(type, "cancel_preview")) {
    portENTER_CRITICAL(&stateMux); preview.station = -1; portEXIT_CRITICAL(&stateMux);
  } else { sendAck(id, "unknown command"); return; }
  sendAck(id); sendState();
}

void audioStatus(void *context, int code, const char *message) {
  wifiLog().printf("[%s:%d] %s\r\n", static_cast<const char *>(context), code, message);
}
// ESP8266Audio 1.9.7 exposes the current libmad frame to subclasses. The file
// read position is ahead by decoder lookahead; this position follows the frame
// being converted to PCM instead of the prefetched compressed bytes.
class PositionedMp3 final : public AudioGeneratorMP3 {
 public:
  uint32_t playbackBytePosition() const {
    return stream && stream->this_frame ? uint32_t(lastReadPos) + uint32_t(stream->this_frame - buff) : 0;
  }
};
void audioTask(void *) {
  I2sAudioOutput output(SOMAPLAYER_I2S_BCLK, SOMAPLAYER_I2S_WS, SOMAPLAYER_I2S_DATA);
  uint8_t *memory = static_cast<uint8_t *>(heap_caps_malloc(AudioStartGate::kCapacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  const bool inPsram = memory != nullptr;
  if (!memory) memory = static_cast<uint8_t *>(heap_caps_malloc(AudioStartGate::kCapacity, MALLOC_CAP_8BIT));
  if (!memory) {
    wifiLog().println("[buffer] Cannot allocate 64 KiB audio reserve.");
    setStatus(PlaybackStatus::Error, false);
    vTaskDelete(nullptr);
    return;
  }
  std::unique_ptr<uint8_t, void (*)(void *)> storage(memory, heap_caps_free);
  wifiLog().printf("[buffer] 64 KiB audio reserve allocated in %s.\r\n", inPsram ? "PSRAM" : "internal RAM");
  AudioStartGate gate;
  std::unique_ptr<HttpAudioSource> source;
  std::unique_ptr<BufferedAudioSource> buffered;
  std::unique_ptr<PositionedMp3> decoder;
  std::unique_ptr<StreamMetadata> streamMetadata(new StreamMetadata());
  int active = -1, relay = 0, appliedVolume = -1;
  uint32_t nextAttempt = 0, lastStats = 0;
#ifdef SOMAPLAYER_PROFILE_EQ
  uint32_t lastService = 0, maxServiceGap = 0;
#endif
  bool clockStarted = false, wasConnected = false;
  auto stop = [&]() {
    output.setMuted(true);
    if (decoder && decoder->isRunning()) decoder->stop();
    decoder.reset(); output.stop(); buffered.reset(); source.reset();
    gate.reset(millis());
    streamMetadata->reset();
#ifdef SOMAPLAYER_PROFILE_EQ
    lastService = maxServiceGap = 0;
#endif
  };
  for (;;) {
    const auto desired = getPlayback();
    if (desired.station != active) {
      stop(); active = desired.station; relay = 0; nextAttempt = millis();
    }
    if (appliedVolume != desired.volume) {
      output.SetGain(desired.volume / 100.0f); appliedVolume = desired.volume;
    }
    output.setEqualizer(desired.equalizer);
    const uint32_t now = millis();
    wifiNetworkTick(now);
    if (wifiSetupActive() || !wifiCredentialsAvailable()) {
      if (buffered) stop();
      wasConnected = false;
      setStatus(wifiSetupActive() ? PlaybackStatus::WifiSetup : PlaybackStatus::Credentials,
                WiFi.status() == WL_CONNECTED, active);
      vTaskDelay(pdMS_TO_TICKS(20)); continue;
    }
    if (WiFi.status() != WL_CONNECTED) {
      if (buffered) stop();
      wasConnected = false;
      setStatus(PlaybackStatus::Wifi, false, active);
      vTaskDelay(pdMS_TO_TICKS(20)); continue;
    }
    if (!wasConnected) nextAttempt = now;
    wasConnected = true;
    if (!clockStarted) { configTime(0, 0, "pool.ntp.org", "time.google.com"); clockStarted = true; }
    if (buffered) {
#ifdef SOMAPLAYER_PROFILE_EQ
      const uint32_t service = micros();
      if (gate.playing() && lastService && service - lastService > maxServiceGap)
        maxServiceGap = service - lastService;
      lastService = gate.playing() ? service : 0;
#endif
      bool healthy = buffered->loop();
      size_t queued = buffered->getFillLevel();
      if (healthy && gate.needsRefill(queued)) {
        healthy = output.setMuted(true);
        gate.reset(now);
        setStatus(PlaybackStatus::Buffering, true, active);
        wifiLog().printf("[buffer] Refilling silently: %u bytes remain.\r\n", unsigned(queued));
      }
      if (!gate.playing() && (!source->isOpen() || gate.timedOut(now))) healthy = false;
      if (healthy && gate.readyToWarm(queued)) {
        if (!decoder) {
          decoder.reset(new PositionedMp3());
          decoder->RegisterStatusCB(audioStatus, const_cast<char *>("MP3"));
          healthy = decoder->begin(buffered.get(), &output);
        }
        if (healthy) {
          gate.startWarmup(output.submittedSamples(), millis());
          wifiLog().printf("[buffer] Prefill ready: %u bytes; warming decoder while muted.\r\n", unsigned(queued));
        }
      }
      if (healthy && !gate.filling()) {
        healthy = decoder && !output.failed() && decoder->isRunning() && decoder->loop();
        queued = buffered->getFillLevel();
        // Recheck after decode, which may consume several MP3 frames at once.
        if (healthy && gate.needsRefill(queued)) {
          healthy = output.setMuted(true); gate.reset(millis());
          setStatus(PlaybackStatus::Buffering, true, active);
        } else if (healthy && gate.readyToPlay(queued, output.submittedSamples(), output.sampleRate())) {
          healthy = source->isOpen() && output.setMuted(false, 500);
          if (healthy) {
            gate.markPlaying(); setStatus(PlaybackStatus::Playing, true, active);
            wifiLog().printf("[buffer] Playback released: %u bytes reserve, rate=%u Hz.\r\n",
                          unsigned(queued), output.sampleRate());
          }
        }
      }
      if (healthy && gate.playing() && decoder)
        streamMetadata->update(decoder->playbackBytePosition(), millis(), output.dmaQueueMs());
      if (!healthy) {
        wifiLog().println("[buffer] Stream/decoder failed or buffering timed out.");
        stop(); setStatus(PlaybackStatus::Retry, true, active); nextAttempt = millis() + 5000;
      } else if (now - lastStats >= 3000) {
        lastStats = now;
        wifiLog().printf("[player] %s RSSI=%ddBm volume=%d rate=%u frames=%u DMA-starvations=%u EQ-clips=%u buffer=%u muted=%u heap=%u\r\n",
                      kStations[active].id, int(WiFi.RSSI()), appliedVolume, output.sampleRate(), output.submittedSamples(),
                      output.starvations(), output.eqClips(), unsigned(queued), output.muted(), ESP.getFreeHeap());
#ifdef SOMAPLAYER_PROFILE_EQ
        output.logEqualizerProfile(maxServiceGap);
        maxServiceGap = 0;
#endif
      }
      vTaskDelay(1); continue;
    }
    if (int32_t(now - nextAttempt) < 0) { vTaskDelay(pdMS_TO_TICKS(10)); continue; }
    setStatus(PlaybackStatus::Connecting, true, active);
    const char *url = kStationStreams[active][relay];
    relay = (relay + 1) % 4;
    wifiLog().printf("[player] Opening %s\r\n", url);
    source.reset(new HttpAudioSource());
    streamMetadata->reset(active);
    source->onMetadata(StreamMetadata::receive, streamMetadata.get());
    const bool opened = source->open(url);
    // A serial command may have changed selection while HTTP was opening.
    if (getPlayback().station != active) { stop(); continue; }
    if (opened) {
      buffered.reset(new BufferedAudioSource(*source, storage.get(), AudioStartGate::kCapacity));
      output.setMuted(true); gate.reset(millis());
      setStatus(PlaybackStatus::Buffering, true, active);
      wifiLog().println("[buffer] Waiting for 48 KiB before decoder startup.");
    } else {
      stop(); setStatus(PlaybackStatus::Retry, true, active); nextAttempt = millis() + 5000;
    }
    vTaskDelay(1);
  }
}
}

void setup() {
  Serial.begin(115200); delay(300);
  ui.setRxBufferSize(2048); ui.begin(115200, SERIAL_8N1, 13, 14);
  audioLogger = &wifiLog();
  wifiLog().println("\r\nSomaPlayer integrated I2S player: UART RX13/TX14, BCLK5/WS6/DATA7");
  wifiConsoleBegin(kWifiSsid, kWifiPassword);
  restorePlaybackSettings();
  WiFi.persistent(false); WiFi.mode(WIFI_STA); WiFi.setSleep(false); WiFi.setAutoReconnect(false);
  // Decode on core 1 above Arduino loop priority. HTTPS work stays on core 0.
  tasksReady = xTaskCreatePinnedToCore(audioTask, "audio", 16384, nullptr, 2, nullptr, 1) == pdPASS;
  if (tasksReady && xTaskCreatePinnedToCore(metadataTask, "metadata", 12288, nullptr, 1, nullptr, 0) != pdPASS) {
    wifiLog().println("[metadata] Task allocation failed; audio remains available.");
    portENTER_CRITICAL(&stateMux);
    for (auto &track : tracks) track.failed = true;
    portEXIT_CRITICAL(&stateMux);
  }
}
void loop() {
  wifiConsolePoll();
  if (takeDisplayUpdateRequest()) {
    runDisplayUpdateBridge(ui); receiver = LineReader(); finishDisplayUpdate();
  }
  unsigned processed = 0;
  while (ui.available() && processed++ < 2048) if (receiver.push(char(ui.read()))) handleLine(receiver.text());
  portENTER_CRITICAL(&stateMux);
  if (preview.station >= 0 && millis() - preview.touchedAt >= 7000) preview.station = -1;
  portEXIT_CRITICAL(&stateMux);
  if (millis() - lastStateAt >= 1000) {
    lastStateAt = millis(); sendState();
    sendTrack(getPlayback().station, 0);
    const auto request = getPreview();
    if (request.station >= 0) sendTrack(request.station, request.request);
  }
  delay(1);
}
