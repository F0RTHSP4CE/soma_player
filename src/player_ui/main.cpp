#include <Arduino.h>
#include <ArduinoJson.h>
#include <HardwareSerial.h>
#include <cstring>
#include "ParallelDisplay.h"
#include "StationArtwork.h"
#include "PlayerProtocol.h"
#include "DetentEncoder.h"
#include "EncoderTrace.h"
#include "EncoderEvents.h"
#include "VolumeAcceleration.h"
#include "ExternalFlashProbe.h"
#include "UiFields.h"
#include "StationDescriptions.generated.h"
#include "KnobLeds.h"
#include "StationLedThemes.generated.h"
#ifdef SOMAPLAYER_DISPLAY_BOOTLOADER
#include "FirmwareUpdate.h"
#endif
#ifdef SOMAPLAYER_DISPLAY_BENCH
#include "DisplayBench.h"
extern "C" { volatile DisplayBenchResults displayBenchResults = {}; }
#endif
#ifdef SOMAPLAYER_RENDER_CHECK
#include "UiRenderCheck.h"
extern "C" { volatile UiRenderCheckResult uiRenderCheckResult = {}; }
#endif

using namespace player;
extern "C" { volatile EncoderTrace encoderTrace = {}; }
extern "C" { volatile uint32_t encoderQueueDropped = 0; }
namespace {
constexpr uint16_t kBg = 0x1082, kAmber = 0xED28, kWhite = 0xEF5D, kDim = 0x8410;
constexpr uint16_t kDescription = 0x7616;  // Muted teal, distinct from track text.
constexpr uint16_t kBlack = 0x0000;
ParallelDisplay screen;
UiFields fields(screen);
KnobLeds knobLeds;
int paintedCover = -2, paintedVolume = -2;
int paintedTrackTitleHeight = -1;
int paintedCountdown = -1;
int paintedWifiSignal = -2;
bool paintedVolumePopup = false;
constexpr uint32_t kVolumePopupMs = 3000;
constexpr uint16_t kPopupBg = 0x18E3;
constexpr int kPopupWidth = 448, kPopupHeight = 84;
constexpr int kPopupX = (480 - kPopupWidth) / 2, kPopupY = (320 - kPopupHeight) / 2;
constexpr int kPopupGutter = 3;
constexpr int kCountdownWidth = 480;
bool haveLayout = false, tuningLayout = false;
HardwareSerial link(PA3, PA2);  // RS232 header: USART2 RX, TX.
LineReader receiver;
UiControls controls;
DetentEncoder encoder;
EncoderEvents encoderEvents;
VolumeAcceleration volumeAcceleration;
uint8_t tracePrevious = 3;
int currentStation = kStartupStation;
char playbackStatus[20] = "starting";
bool wifiConnected = false, haveState = false, connected = false;
int wifiRssi = -127;
uint32_t sequence = 0, lastState = 0, lastQuery = 0, lastPreviewSent = 0;
uint32_t previewId = 0, volumeChanged = 0, lastRender = 0;
uint32_t lastVolumeSent = 0;
int previewStation = -1;
bool fullDirty = true, infoDirty = true, volumeDirty = true, volumeEmphasis = false;
bool tuningSelectionDirty = false;
struct DisplayTrack {
  char title[kTitleBytes] = {}, artist[kArtistBytes] = {}, status[16] = "loading";
  uint32_t receivedAt = 0, ageAtReceipt = 0;
} trackCache[kStationCount];
struct Pending {
  uint32_t id = 0, sentAt = 0;
  int value = 0;
  unsigned tries = 0;
} pendingVolume, pendingSelect;

uint8_t encoderState() {
  return ((GPIOA->IDR & GPIO_PIN_8) ? 2 : 0) | ((GPIOC->IDR & GPIO_PIN_9) ? 1 : 0);
}
void encoderChanged() {
  const uint8_t state = encoderState();
  const int8_t detent = encoder.update(state);
  const uint8_t changed = tracePrevious ^ state;
  tracePrevious = state;
  const uint32_t count = encoderTrace.count;
  auto &event = encoderTrace.events[count % 256];
  const uint32_t timestamp = micros();
  event.micros = timestamp; event.state = state; event.detent = detent; event.changed = changed;
  if (changed == 3) ++encoderTrace.invalid;
  if (detent > 0) ++encoderTrace.positive;
  if (detent < 0) ++encoderTrace.negative;
  __DMB(); encoderTrace.count = count + 1;
  if (detent && !encoderEvents.push({timestamp, detent})) ++encoderQueueDropped;
}
uint32_t nextId() { if (++sequence == 0) ++sequence; return sequence; }
void send(JsonDocument &doc) { serializeJson(doc, link); link.write('\n'); }
void simple(const char *type) {
  StaticJsonDocument<128> doc;
  doc["v"] = kProtocolVersion; doc["type"] = type; doc["id"] = nextId(); send(doc);
}
void transmitPending(Pending &pending, const char *type) {
  StaticJsonDocument<192> doc;
  doc["v"] = kProtocolVersion; doc["type"] = type; doc["id"] = pending.id;
  if (!strcmp(type, "volume")) doc["value"] = pending.value;
  else doc["station"] = kStations[pending.value].id;
  send(doc); pending.sentAt = millis(); ++pending.tries;
  if (!strcmp(type, "volume")) lastVolumeSent = pending.sentAt;
}
void queueVolume() {
  pendingVolume = {nextId(), 0, controls.desiredVolume, 0};
}
void sendPreview() {
  previewId = nextId(); previewStation = controls.candidate;
  lastPreviewSent = millis();
  StaticJsonDocument<192> doc;
  doc["v"] = kProtocolVersion; doc["type"] = "preview"; doc["id"] = previewId;
  doc["station"] = kStations[previewStation].id; send(doc);
}
void stopPreview() { previewId = 0; previewStation = -1; simple("cancel_preview"); }

void receive() {
  unsigned count = 0;
  while (link.available() && count++ < 4096) {
    if (!receiver.push(char(link.read()))) continue;
    StaticJsonDocument<1536> doc;
    if (deserializeJson(doc, receiver.text(), DeserializationOption::NestingLimit(4)) ||
        doc["v"] != kProtocolVersion || !doc["type"].is<const char *>()) continue;
    const char *type = doc["type"];
#ifdef SOMAPLAYER_DISPLAY_BOOTLOADER
    if (!strcmp(type, "display_update")) {
      screen.fillScreen(kBg);
      screen.setCursor(16, 80); screen.setTextSize(2); screen.setTextColor(kAmber);
      screen.print("Updating display firmware");
      __HAL_RCC_PWR_CLK_ENABLE(); HAL_PWR_EnableBkUpAccess();
      RTC->BKP0R = fwupdate::kEnterMagic; __DSB(); NVIC_SystemReset();
    }
#endif
    if (!strcmp(type, "state")) {
      const int station = stationIndex(doc["station"] | "");
      if (station < 0 || !doc["volume"].is<int>() || doc["volume"].as<int>() < 0 ||
          doc["volume"].as<int>() > 100 || !doc["status"].is<const char *>() || !doc["wifi"].is<bool>()) continue;
      lastState = millis(); haveState = true;
      if (!connected) { connected = true; fullDirty = true; }
      if (!pendingSelect.id || pendingSelect.value == station) {
        if (station != currentStation) { currentStation = station; fullDirty = true; }
        if (strcmp(playbackStatus, doc["status"])) { copyText(playbackStatus, doc["status"]); infoDirty = true; }
      }
      if (!pendingVolume.id && controls.desiredVolume != doc["volume"].as<int>()) {
        controls.desiredVolume = doc["volume"]; volumeDirty = true;
      }
      if (wifiConnected != doc["wifi"].as<bool>()) { wifiConnected = doc["wifi"]; infoDirty = true; }
      const int rssi = doc["rssi"].is<int>() ? doc["rssi"].as<int>() : -127;
      if (wifiRssi != rssi) { wifiRssi = rssi; infoDirty = true; }
    } else if (!strcmp(type, "track")) {
      const int station = stationIndex(doc["station"] | "");
      if (station < 0 || !doc["id"].is<uint32_t>() || !doc["metadata"].is<const char *>()) continue;
      const uint32_t id = doc["id"];
      // Reject superseded previews; active metadata always uses id=0.
      if (!acceptsTrackResponse(station, id, controls.tuning, currentStation, controls.candidate, previewId)) continue;
      DisplayTrack fresh;
      copyText(fresh.title, doc["title"] | ""); copyText(fresh.artist, doc["artist"] | "");
      copyText(fresh.status, doc["metadata"]);
      fresh.receivedAt = millis(); fresh.ageAtReceipt = doc["age"] | 0U;
      auto &cached = trackCache[station];
      if (strcmp(cached.title, fresh.title) || strcmp(cached.artist, fresh.artist) || strcmp(cached.status, fresh.status)) {
        cached = fresh;
        if (station == (controls.tuning ? controls.candidate : currentStation)) infoDirty = true;
      } else { cached.receivedAt = fresh.receivedAt; cached.ageAtReceipt = fresh.ageAtReceipt; }
    } else if (!strcmp(type, "ack") || !strcmp(type, "error")) {
      const uint32_t id = doc["id"] | 0U;
      if (id && id == pendingVolume.id) pendingVolume.id = 0;
      if (id && id == pendingSelect.id) { pendingSelect.id = 0; infoDirty = true; }
      if (!strcmp(type, "error")) { simple("get_state"); infoDirty = true; }
    }
  }
}

// The bundled GFX font is ASCII. Preserve UTF-8 on UART, show one '?' per
// unsupported codepoint rather than rendering each UTF-8 byte as a glyph.
void asciiText(const char *source, char *out, size_t size) {
  size_t used = 0;
  for (size_t i = 0; source[i] && used + 1 < size; ++i) {
    const uint8_t c = source[i];
    if (c >= 32 && c < 127) out[used++] = c;
    else if (c < 128) out[used++] = ' ';
    else if ((c & 0xC0) != 0x80) out[used++] = '?';
  }
  out[used] = 0;
}
void label(int x, int y, const char *text, uint8_t size = 2, uint16_t color = kWhite,
           uint16_t background = kBg) {
#if SOMAPLAYER_UI_FONTS
  fields.label(x, y, text, size, color, background);
#else
  screen.setTextSize(size); screen.setTextColor(color, background); screen.setCursor(x, y); screen.print(text);
#endif
}
void wrapped(int x, int y, const char *source, unsigned columns, unsigned rows, uint8_t size,
             uint16_t color = kWhite, uint16_t background = kBg) {
#if SOMAPLAYER_UI_FONTS
  fields.wrapped(x, y, std::min(int(screen.width()) - x, int(columns * 6 * size)), source, rows, size, color, background);
#else
  char text[128]; asciiText(source, text, sizeof(text));
  size_t at = 0, total = strlen(text);
  for (unsigned row = 0; row < rows && at < total; ++row) {
    char line[64]; size_t count = total - at;
    if (count > columns) count = columns;
    if (at + count < total && row + 1 < rows) {
      size_t split = count;
      while (split && text[at + split] != ' ') --split;
      if (split) count = split;
    }
    memcpy(line, text + at, count); line[count] = 0;
    if (row + 1 == rows && at + count < total && count >= 3) memcpy(line + count - 3, "...", 3);
    label(x, y + row * (8 * size + 3), line, size, color, background);
    at += count; while (text[at] == ' ') ++at;
  }
#endif
}
bool isStale(const DisplayTrack &track) {
  return !strcmp(track.status, "stale") ||
         uint64_t(track.ageAtReceipt) + uint32_t(millis() - track.receivedAt) >= kMetadataStaleMs;
}

void field(Field id, int x, int y, int w, int h, const char *text,
           unsigned columns, unsigned rows = 1, uint8_t size = 2,
           uint16_t color = kWhite, uint16_t background = kBg) {
  fields.text(id, x, y, w, h, text, columns, rows, size, color, background);
}
void drawCover(int station, int x, int y, uint8_t step = 1) {
  if (paintedVolumePopup) return;
  if (paintedCover == station) return;
  const auto *art = station >= 0 ? stationArtwork(kStations[station].id) : nullptr;
  if (art) screen.blitRgb565(x, y, 128, 128, art, step);
  else fields.placeholder(x, y, 128 / step, kAmber, kBg);
  paintedCover = station;
  ++uiRenderStats.covers;
}
void newLayout() {
  fields.invalidate(); paintedCover = paintedVolume = -2;
  paintedTrackTitleHeight = -1;
  paintedVolumePopup = false;
  paintedCountdown = -1;
  paintedWifiSignal = -2;
  ++uiRenderStats.layouts;
}
void drawTrackFields(bool tuning, const char *title, const char *artist,
                     bool hasTrack, bool stale) {
  const Field titleId = tuning ? Field::TuningTitle : Field::Title;
  const int titleHeight = fields.textHeight(titleId, title, 316, typography::kBodyHeight, 26, 2, 2);
  const int savedHeight = typography::kBodyHeight - titleHeight;
  const int artistY = typography::kListenArtistY - savedHeight;
  const int staleY = typography::kListenStaleY - savedHeight;
  if (titleHeight != paintedTrackTitleHeight) {
    // Clear only exposed gaps. Opaque field blits overwrite the old text;
    // this also removes the old second line and shifted artist/stale badge.
    const int titleBottom = typography::kListenTitleY + titleHeight;
    screen.fillRect(152, titleBottom, 316, artistY - titleBottom, kBg);
    screen.fillRect(152, artistY + typography::kBodyHeight, 316,
                    staleY - artistY - typography::kBodyHeight, kBg);
    screen.fillRect(152, staleY + 8, 316, typography::kListenStaleY - staleY, kBg);
    paintedTrackTitleHeight = titleHeight;
  }
  field(titleId, 152, typography::kListenTitleY, 316, titleHeight, title, 26, 2, 2, hasTrack ? kWhite : kDim);
  field(tuning ? Field::TuningArtist : Field::Artist, 152, artistY, 316, typography::kBodyHeight,
        artist, 26, 2, 2, kDim);
  field(tuning ? Field::TuningStale : Field::Stale, 152, staleY, 316, 8,
        stale ? "Last known track info" : "", 52, 1, 1, kAmber);
}
void drawTuningSelection() {
  char counter[16];
  snprintf(counter, sizeof(counter), "%02d / %02d", controls.candidate + 1, kStationCount);
  field(Field::Counter, 320, 10, 108, typography::kHeaderHeight, counter, 9, 1, 2, kBlack, kAmber);
  drawCover(controls.candidate, 16, 56);
}
void drawWifiSignal() {
  const bool online = connected && wifiConnected;
  const int signal = online ? int(wifiSignalBars(true, wifiRssi)) : -1;
  if (paintedWifiSignal == signal) return;
  const bool tuning = connected && controls.tuning;
  const uint16_t background = tuning ? kAmber : kBg;
  const uint16_t foreground = tuning ? kBlack : kWhite;
  const uint16_t inactive = tuning ? 0xB3A6 : 0x3186;
  screen.fillRect(436, 10, 28, 22, background);
  for (int i = 0; i < 4; ++i) {
    const int height = (i + 1) * 4;
    screen.fillRect(438 + i * 6, 30 - height, 4, height, i < signal ? foreground : inactive);
  }
  if (!online) screen.drawLine(438, 12, 460, 30, tuning ? kBlack : 0xF800);
  paintedWifiSignal = signal;
}
void drawTuningFrame() {
  newLayout();
  screen.fillScreen(kBg);
  screen.fillRect(0, 0, 480, 42, kAmber);
  label(16, 7, "SELECT STATION", 3, kBlack, kAmber);
  screen.drawFastHLine(0, 35, 480, kBlack);
  screen.drawFastHLine(0, 42, 480, kBlack);
  screen.drawFastHLine(16, 287, 448, kAmber);
  field(Field::Footer, 16, 296, 448, typography::kFooterHeight, "TURN Browse          PRESS Confirm", 37);
  drawTuningSelection();
}

void drawTuningInfo() {
  field(Field::TuningStation, 152, 50, 316, typography::kHeaderHeight, kStations[controls.candidate].name, 26);
  field(Field::TuningDescription, 16, typography::kDescriptionY, 448, typography::kDescriptionHeight,
        kStationDescriptions[controls.candidate], 37, 3, 2, kDescription);
  const auto &track = trackCache[controls.candidate];
  const bool hasTrack = track.title[0] || track.artist[0];
  const char *title = hasTrack ? (track.title[0] ? track.title : "Title unavailable") :
      !strcmp(track.status, "unavailable") ? "Track info unavailable" : "Loading track info...";
  drawTrackFields(true, title, hasTrack ? (track.artist[0] ? track.artist : "Artist unavailable") : "",
                  hasTrack, hasTrack && isStale(track));
}

const char *statusLabel() {
  if (!strcmp(playbackStatus, "wifi_setup")) return "USB SETUP";
  if (!strcmp(playbackStatus, "credentials")) return "SET WIFI";
  if (!strcmp(playbackStatus, "error")) return "ERROR";
  if (pendingSelect.id || !strcmp(playbackStatus, "connecting")) return "CONNECTING";
  if (!strcmp(playbackStatus, "buffering")) return "BUFFERING";
  if (!strcmp(playbackStatus, "playing")) return "LIVE";
  if (!strcmp(playbackStatus, "retry")) return "RETRYING";
  if (!strcmp(playbackStatus, "wifi")) return "OFFLINE";
  return "STARTING";
}
void drawInfo() {
  if (connected && controls.tuning) { drawTuningInfo(); return; }
  field(Field::Status, 156, 12, 154, typography::kHeaderHeight, connected ? statusLabel() : "", 14, 1, 2, kAmber);
  field(Field::Station, 152, 50, 316, typography::kHeaderHeight,
        connected ? kStations[currentStation].name : haveState ? "Player link lost" : "Starting radio...",
        26, 1, 2, connected ? kWhite : kAmber);
  const auto &track = trackCache[currentStation];
  const bool hasTrack = track.title[0] || track.artist[0];
  const char *title = !connected ? "Waiting for ESP32 connection" :
      hasTrack ? (track.title[0] ? track.title : "Title unavailable") :
      !strcmp(track.status, "unavailable") ? "Track info unavailable" : "Loading track info...";
  const char *artist = !connected ? (haveState ? "Audio may still be playing" : "Playback starts automatically") :
      hasTrack ? (track.artist[0] ? track.artist : "Artist unavailable") : "";
  if (!(connected && volumeEmphasis)) {
    drawTrackFields(false, title, artist, connected && hasTrack, connected && hasTrack && isStale(track));
    field(Field::Description, 16, typography::kDescriptionY, 448, typography::kDescriptionHeight,
          connected || haveState ? kStationDescriptions[currentStation] : "", 37, 3, 2, kDescription);
  }
  field(Field::Footer, 26, 296, 438, typography::kFooterHeight,
        connected ? "TURN Volume     PRESS Tune" : "Waiting for player connection", 36);
}
void drawVolume() {
  if (controls.tuning) return;
  const int volume = connected ? controls.desiredVolume : -1;
  char text[20] = {};
  if (connected) snprintf(text, sizeof(text), volume ? "VOL %d%%" : "MUTED", volume);
  field(Field::Volume, 314, 12, 114, typography::kHeaderHeight, text, 9, 1, 2, volumeEmphasis ? kAmber : kWhite);
  if (!connected || !volumeEmphasis) return;
  if (!paintedVolumePopup) {
    screen.fillRect(kPopupX - kPopupGutter, kPopupY - kPopupGutter,
                    kPopupWidth + 2 * kPopupGutter, kPopupHeight + 2 * kPopupGutter, kBg);
    screen.fillRect(kPopupX, kPopupY, kPopupWidth, kPopupHeight, kPopupBg);
    screen.drawRect(kPopupX, kPopupY, kPopupWidth, kPopupHeight, kAmber);
    label(kPopupX + 16, kPopupY + 16, "VOLUME", 2, kWhite, kPopupBg);
    paintedVolumePopup = true; paintedVolume = -2;
  }
  for (int i = 0; i < 25; ++i) {
    const auto fillWidth = [i](int value) {
      int units = value - i * 4;
      if (units < 0) units = 0;
      if (units > 4) units = 4;
      return (units * 14 + 2) / 4;  // Distinct widths for every one-percent step.
    };
    const int oldWidth = fillWidth(paintedVolume), newWidth = fillWidth(volume);
    const int x = kPopupX + 24 + i * 16;
    if (paintedVolume == -2 || (paintedVolume < 0) != (volume < 0)) {
      screen.fillRect(x, kPopupY + 52, 14, 16, 0x39C7);
      if (newWidth) screen.fillRect(x, kPopupY + 52, newWidth, 16, kAmber);
      ++uiRenderStats.bars;
    } else if (newWidth != oldWidth) {
      // Patch just the changing edge; never blank the existing filled section.
      if (newWidth > oldWidth) screen.fillRect(x + oldWidth, kPopupY + 52, newWidth - oldWidth, 16, kAmber);
      else screen.fillRect(x + newWidth, kPopupY + 52, oldWidth - newWidth, 16, 0x39C7);
      ++uiRenderStats.bars;
    }
  }
  paintedVolume = volume;
}
void drawListeningFrame() {
  newLayout();
  screen.fillScreen(kBg); label(16, 12, "SomaPlayer", 2);
  screen.drawFastHLine(16, 38, 448, kAmber);
  screen.drawFastHLine(16, 288, 448, kAmber);
  drawCover(connected || haveState ? currentStation : -1, 16, 56);
}
int countdownWidth(uint32_t now) {
  const unsigned long elapsed = static_cast<unsigned long>(now - controls.lastActivity);
  if (elapsed >= kTuningTimeoutMs) return 0;
  return ((kTuningTimeoutMs - elapsed) * kCountdownWidth + kTuningTimeoutMs - 1) / kTuningTimeoutMs;
}
void drawTuningCountdown(int width) {
  const int previous = paintedCountdown < 0 ? 0 : paintedCountdown;
  // Patch only the changing edge, without redrawing the header or its text.
  if (width > previous) screen.fillRect(previous, 36, width - previous, 6, kAmber);
  else if (width < previous) screen.fillRect(width, 36, previous - width, 6, kBg);
  paintedCountdown = width;
}
void render() {
  const uint32_t now = millis();
  const bool tuning = connected && controls.tuning;
  const int countdown = tuning ? countdownWidth(now) : -1;
  const bool countdownDirty = tuning && countdown != paintedCountdown;
  static uint32_t lastAgeCheck = 0;
  if (now - lastAgeCheck >= 1000) { lastAgeCheck = now; infoDirty = true; }
  if (!(fullDirty || tuningSelectionDirty || infoDirty || volumeDirty || countdownDirty) || now - lastRender < 40) return;
  lastRender = now;
  const bool changedLayout = !haveLayout || tuningLayout != tuning;
  if (changedLayout) {
    if (tuning) drawTuningFrame();
    else drawListeningFrame();
    haveLayout = true; tuningLayout = tuning;
    infoDirty = volumeDirty = true;
  }
  if (paintedVolumePopup && !(connected && !controls.tuning && volumeEmphasis)) {
    // Clear only gaps between the covered artwork/text fields. Completed blits
    // restore the fields themselves without blanking them on the LCD first.
    screen.fillRect(144, kPopupY, 8, kPopupHeight, kBg);
    screen.fillRect(16, 184, 128, kPopupY + kPopupHeight - 184, kBg);
    paintedTrackTitleHeight = -1;
    screen.fillRect(152, typography::kListenStaleY + 8, 312, kPopupY + kPopupHeight - typography::kListenStaleY - 8, kBg);
    screen.fillRect(16, kPopupY + kPopupHeight, 448,
                    typography::kDescriptionY - kPopupY - kPopupHeight, kBg);
    for (Field id : {Field::Title, Field::Artist, Field::Stale, Field::Description}) fields.invalidate(id);
    paintedVolumePopup = false; paintedVolume = -2; paintedCover = -2;
    fullDirty = infoDirty = true;
  }
  if (fullDirty || tuningSelectionDirty) {
    if (tuning) drawTuningSelection();
    else drawCover(connected || haveState ? currentStation : -1, 16, 56);
    infoDirty = true;
  }
  if (fullDirty) volumeDirty = true;
  if (infoDirty) drawInfo();
  if (volumeDirty) drawVolume();
  drawWifiSignal();
  if (tuning) drawTuningCountdown(countdown);
  fullDirty = infoDirty = volumeDirty = false;
  tuningSelectionDirty = false;
}
#ifdef SOMAPLAYER_DISPLAY_BENCH
template <typename Draw> void measure(unsigned backend, unsigned metric, Draw draw) {
  auto &result = displayBenchResults.backends[backend].metrics[metric];
  result.minCycles = UINT32_MAX; result.maxCycles = result.totalCycles = 0;
  draw();  // Warm flash/code paths; exclude one-time effects from timed trials.
  for (uint32_t trial = 0; trial < displayBenchResults.repeats; ++trial) {
    __DSB(); const uint32_t start = DWT->CYCCNT;
    draw();
    __DSB(); const uint32_t elapsed = DWT->CYCCNT - start;
    if (elapsed < result.minCycles) result.minCycles = elapsed;
    if (elapsed > result.maxCycles) result.maxCycles = elapsed;
    result.totalCycles += elapsed;
  }
}
void runDisplayBench() {
  displayBenchResults.magic = 0x53504442;  // SPDB
  displayBenchResults.version = 1; displayBenchResults.status = 1;
  displayBenchResults.reserved = 1;  // FSMC opaque-glyph batching enabled.
  displayBenchResults.hclk = HAL_RCC_GetHCLKFreq(); displayBenchResults.repeats = 5;
  const uint32_t startMs = millis();
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0; DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  __DSB();
  const uint32_t startCycles = DWT->CYCCNT;
  delay(1);
  if (DWT->CYCCNT == startCycles) { displayBenchResults.status = 3; return; }
  connected = haveState = wifiConnected = true;
  currentStation = 0; controls.candidate = 1; controls.desiredVolume = 42;
  copyText(playbackStatus, "playing");
  copyText(trackCache[0].title, "Juno (Stoned By Klangstein)");
  copyText(trackCache[0].artist, "Thomas Lemmer With Setsuna");
  copyText(trackCache[1].title, "Isotope"); copyText(trackCache[1].artist, "Sam Rosenthal");
  for (auto &track : trackCache) { copyText(track.status, "fresh"); track.receivedAt = millis(); }
  for (unsigned backend = 0; backend < 2; ++backend) {
    volumeEmphasis = false;
    displayBenchResults.stage = 100 + backend;
    displayBenchResults.backends[backend].panelId = screen.begin(
        backend == 0 ? ParallelDisplay::Backend::Gpio : ParallelDisplay::Backend::Fsmc);
    displayBenchResults.backends[backend].ready = screen.ready();
    if (!screen.ready()) { displayBenchResults.status = 3; return; }
    displayBenchResults.stage = backend * 8 + 1;
    measure(backend, 0, [] { screen.fillScreen(kBg); });
    displayBenchResults.stage++;
    measure(backend, 1, [] { screen.blitRgb565(16, 56, 128, 128, stationArtwork(kStations[0].id)); });
    displayBenchResults.stage++;
    measure(backend, 2, [] { screen.blitRgb565(216, 56, 128, 128, stationArtwork(kStations[1].id), 2); });
    displayBenchResults.stage++;
    measure(backend, 3, [] {
      label(16, 40, "SomaPlayer", 3);
      wrapped(152, 98, "Juno (Stoned By Klangstein)", 26, 2, 2);
      wrapped(152, 140, "Thomas Lemmer With Setsuna", 26, 2, 2, kDim);
    });
    controls.tuning = false;
    displayBenchResults.stage++;
    measure(backend, 4, [] { drawListeningFrame(); drawInfo(); drawVolume(); });
    controls.tuning = true;
    displayBenchResults.stage++;
    measure(backend, 5, [] { drawTuningFrame(); drawTuningInfo(); });
    displayBenchResults.stage++;
    controls.candidate = 1;
    measure(backend, 6, [] {
      controls.candidate = (controls.candidate + 1) % kStationCount;
      drawTuningSelection(); drawTuningInfo();
    });
    controls.tuning = false;
    displayBenchResults.stage++;
    volumeEmphasis = true;
    measure(backend, 7, [] {
      controls.desiredVolume = controls.desiredVolume == 42 ? 44 : 42;
      drawVolume();
    });
  }
  displayBenchResults.elapsedMs = millis() - startMs;
  displayBenchResults.status = 2; __DSB();
  screen.fillScreen(kBg); label(16, 12, "GPIO / FSMC: microseconds", 2, kAmber);
  const char *names[] = {"Fill", "Cover128", "Cover64", "Text", "Listening", "Tuning full", "Tuning part", "Volume"};
  for (unsigned metric = 0; metric < 8; ++metric) {
    char text[64];
    const uint32_t divisor = displayBenchResults.hclk / 1000000;
    const auto gpio = displayBenchResults.backends[0].metrics[metric].minCycles / divisor;
    const auto fsmc = displayBenchResults.backends[1].metrics[metric].minCycles / divisor;
    snprintf(text, sizeof(text), "%s: %lu / %lu", names[metric], (unsigned long)gpio, (unsigned long)fsmc);
    label(16, 58 + metric * 26, text, 2);
  }
  label(16, 300, "Results in RAM. Restore btt_player after reading.", 1, kAmber);
}
#endif

#ifdef SOMAPLAYER_RENDER_CHECK
void runUiRenderCheck() {
  uiRenderCheckResult.magic = 0x53555243;
  uiRenderCheckResult.version = 1; uiRenderCheckResult.status = 1;
  connected = haveState = wifiConnected = true;
  controls.tuning = false; controls.desiredVolume = 42; volumeEmphasis = false;
  currentStation = 0; copyText(playbackStatus, "playing");
  copyText(trackCache[0].title, "Long title before replacement with more words");
  copyText(trackCache[0].artist, "Original artist");
  fullDirty = true; lastRender = millis() - 40; render();
  const auto fieldMask = [](Field field) { return 1U << unsigned(field); };
  auto check = [&](unsigned index, uint32_t expected, uint32_t covers, uint32_t bars, auto action) {
    uint32_t previous[unsigned(Field::Count)];
    for (unsigned i = 0; i < unsigned(Field::Count); ++i) previous[i] = uiRenderStats.fields[i];
    const uint32_t oldBlits = uiRenderStats.fieldBlits, oldLayouts = uiRenderStats.layouts;
    const uint32_t oldCovers = uiRenderStats.covers, oldBars = uiRenderStats.bars, oldPixels = uiRenderStats.fieldPixels;
    action();
    auto &step = uiRenderCheckResult.steps[index];
    uint32_t mask = 0;
    for (unsigned i = 0; i < unsigned(Field::Count); ++i) if (previous[i] != uiRenderStats.fields[i]) mask |= 1U << i;
    step.mask = mask; step.blits = uiRenderStats.fieldBlits - oldBlits;
    step.layouts = uiRenderStats.layouts - oldLayouts; step.covers = uiRenderStats.covers - oldCovers;
    step.bars = uiRenderStats.bars - oldBars; step.pixels = uiRenderStats.fieldPixels - oldPixels;
    if (mask != expected || step.blits != uint32_t(__builtin_popcount(expected)) ||
        step.layouts || step.covers != covers || step.bars != bars) uiRenderCheckResult.failedMask |= 1U << index;
    uiRenderCheckResult.completed = index + 1;
  };
  check(0, 0, 0, 0, [] { drawInfo(); drawVolume(); drawCover(currentStation, 16, 56); });
  check(1, fieldMask(Field::Artist), 0, 0, [] { copyText(trackCache[0].artist, "Updated artist"); drawInfo(); });
  check(2, fieldMask(Field::Status), 0, 0, [] { copyText(playbackStatus, "connecting"); drawInfo(); });
  check(3, fieldMask(Field::Status), 0, 0, [] { copyText(playbackStatus, "playing"); drawInfo(); });
  check(4, fieldMask(Field::Volume), 0, 0, [] { controls.desiredVolume = 43; drawVolume(); });
  check(5, fieldMask(Field::Volume), 0, 0, [] { controls.desiredVolume = 44; drawVolume(); });
  check(6, fieldMask(Field::Volume), 0, 25, [] { volumeEmphasis = true; drawVolume(); });
  volumeEmphasis = false; volumeDirty = true; lastRender = millis() - 40; render();
  check(7, fieldMask(Field::Title) | fieldMask(Field::Artist) | fieldMask(Field::Stale), 0, 0,
        [] { copyText(trackCache[0].title, "Hi"); drawInfo(); });
  copyText(trackCache[1].title, "Another station title"); copyText(trackCache[1].artist, "Another artist");
  check(8, fieldMask(Field::Station) | fieldMask(Field::Title) | fieldMask(Field::Artist) |
           fieldMask(Field::Description), 1, 0, [] {
    currentStation = 1; fullDirty = true; lastRender = millis() - 40; render();
  });
  controls.tuning = true; controls.candidate = 1; fullDirty = true; lastRender = millis() - 40; render();
  check(9, fieldMask(Field::TuningArtist), 0, 0, [] { copyText(trackCache[1].artist, "Updated preview artist"); drawTuningInfo(); });
  copyText(trackCache[2].title, "Candidate song"); copyText(trackCache[2].artist, "Candidate artist");
  check(10, fieldMask(Field::Counter) |
            fieldMask(Field::TuningStation) | fieldMask(Field::TuningTitle) | fieldMask(Field::TuningArtist) |
            fieldMask(Field::TuningDescription), 1, 0, [] {
    controls.candidate = 2; tuningSelectionDirty = true; lastRender = millis() - 40; render();
  });
  check(11, 0, 0, 0, [] { drawTuningSelection(); drawTuningInfo(); });
  check(12, 0, 0, 0, [] { currentStation = 3; drawTuningInfo(); });
  check(13, fieldMask(Field::TuningStale), 0, 0, [] { copyText(trackCache[2].status, "stale"); drawTuningInfo(); });
  __DSB(); uiRenderCheckResult.status = uiRenderCheckResult.failedMask ? 3 : 2;
}
#endif

void handleEncoder() {
  EncoderEvent event;
  for (unsigned count = 0; count < EncoderEvents::kCapacity && encoderEvents.pop(event); ++count) {
    if (!connected) { volumeAcceleration.reset(); continue; }
    encoderTrace.appliedNet += event.detent;
    const int direction = event.detent * SOMAPLAYER_ENCODER_DIRECTION;
    controls.turnDetent(direction, event.micros, millis(), volumeAcceleration);
    if (controls.tuning) { previewId = 0; previewStation = -1; tuningSelectionDirty = true; }
    else { volumeChanged = millis(); volumeEmphasis = true; volumeDirty = true; queueVolume(); }
  }
  static bool lastRaw = false, pressed = false;
  static uint32_t changedAt = 0;
  const bool raw = digitalRead(PC8) == LOW;
  if (raw != lastRaw) { lastRaw = raw; changedAt = millis(); }
  if (pressed != raw && millis() - changedAt >= 30) {
    pressed = raw;
    if (pressed && connected) {
      volumeAcceleration.reset();
      volumeEmphasis = false; volumeDirty = true;
      if (!controls.tuning) { controls.enter(currentStation, millis()); previewId = 0; previewStation = -1; }
      else {
        controls.tuning = false;
        if (controls.candidate != currentStation) {
          pendingSelect = {nextId(), 0, controls.candidate, 0};
          currentStation = controls.candidate; copyText(playbackStatus, "connecting");
          transmitPending(pendingSelect, "select");
        }
        stopPreview();
      }
      fullDirty = true;
    }
  }
  if (controls.expire(millis())) { volumeAcceleration.reset(); stopPreview(); fullDirty = true; }
  if (volumeEmphasis && millis() - volumeChanged >= kVolumePopupMs) { volumeEmphasis = false; volumeDirty = true; }
}
void retry(Pending &pending, const char *type) {
  if (!pending.id || !pending.tries || millis() - pending.sentAt < 1000) return;
  if (pending.tries >= 3) { pending.id = 0; infoDirty = true; simple("get_state"); return; }
  transmitPending(pending, type);
}
}

void setup() {
  pinMode(PA8, INPUT_PULLUP); pinMode(PC9, INPUT_PULLUP); pinMode(PC8, INPUT_PULLUP);
  for (uint32_t pin : {PC6, PC7, PD13}) { digitalWrite(pin, LOW); pinMode(pin, OUTPUT); }
  for (uint32_t pin : {PA4, PB6, PE6}) { digitalWrite(pin, HIGH); pinMode(pin, OUTPUT); }
  delay(10);  // Let pull-ups/encoder-enable settle before sampling input state.
  tracePrevious = encoderState();
  encoder.reset(tracePrevious, SOMAPLAYER_ENCODER_DETENT_STATE);
  encoderTrace.magic = 0x53454E43; encoderTrace.version = 1;
  encoderTrace.restingState = SOMAPLAYER_ENCODER_DETENT_STATE;
  attachInterrupt(digitalPinToInterrupt(PA8), encoderChanged, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PC9), encoderChanged, CHANGE);
  link.begin(115200); screen.setTextWrap(false);
  knobLeds.begin();
  probeExternalFlash();
  beginStationArtwork();
#ifdef SOMAPLAYER_DISPLAY_BENCH
  runDisplayBench();
  return;
#endif
  screen.begin();
#ifdef SOMAPLAYER_RENDER_CHECK
  runUiRenderCheck();
  return;
#endif
  simple("cancel_preview"); simple("get_state"); render();
}
void loop() {
#if defined(SOMAPLAYER_DISPLAY_BENCH) || defined(SOMAPLAYER_RENDER_CHECK)
  knobLeds.update(millis());
  delay(100);
  return;
#endif
  receive();
  if (connected && millis() - lastState >= 6000) {
    connected = false; controls.tuning = false; previewId = 0;
    pendingVolume.id = pendingSelect.id = 0; fullDirty = true;
    volumeAcceleration.reset();
  }
  handleEncoder();
  if (millis() - lastQuery >= 2000) { lastQuery = millis(); simple("get_state"); }
  if (connected) {
    if (pendingVolume.id && !pendingVolume.tries && millis() - lastVolumeSent >= 50) transmitPending(pendingVolume, "volume");
    retry(pendingVolume, "volume"); retry(pendingSelect, "select");
    if (controls.tuning && millis() - controls.lastActivity >= 500 &&
        (previewStation != controls.candidate || millis() - lastPreviewSent >= 5000)) sendPreview();
  }
  knobled::State lights;
  lights.volumeActive = connected && volumeEmphasis && millis() - volumeChanged < 1500;
  lights.volume = controls.desiredVolume;
  lights.tuning = connected && controls.tuning;
  lights.waiting = !connected || !wifiConnected || strcmp(playbackStatus, "playing");
  lights.palette = kStationLedThemes[lights.tuning ? controls.candidate : currentStation];
  knobLeds.setState(lights);
  knobLeds.update(millis());
  render(); delay(1);
}
