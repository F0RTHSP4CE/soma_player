#include <Arduino.h>
#include <ArduinoJson.h>
#include <HardwareSerial.h>
#include <cstring>
#include "ParallelDisplay.h"
#include "StationArtwork.h"
#include "PlayerProtocol.h"
#include "EqualizerProtocol.h"
#include "DetentEncoder.h"
#include "EncoderEvents.h"
#include "EncoderButton.h"
#include "AdditionalMenu.h"
#include "VolumeAcceleration.h"
#include "UiFields.h"
#include "StationDescriptions.generated.h"
#include "KnobLeds.h"
#include "StationLedThemes.generated.h"
#ifdef SOMAPLAYER_DISPLAY_BOOTLOADER
#include "FirmwareUpdate.h"
#endif

using namespace player;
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
int paintedMenu = -1;
int paintedMenuSeconds = -1;
int paintedItem = -1, paintedBrightness = -1;
bool paintedEqActive = false;
EqualizerMenuView paintedEqView;
AboutMenuView about, paintedAbout;
bool paintedVolumePopup = false;
constexpr int kHeaderY = 12;
constexpr int kStatusX = 146, kStatusWidth = 122;
constexpr int kEqStatusX = 286, kEqStatusWidth = 59;
constexpr int kVolumeX = kEqStatusX + kEqStatusWidth, kVolumeWidth = 89;
constexpr uint32_t kVolumePopupMs = 3000;
constexpr uint32_t kBrightnessSaveDelayMs = 300;
constexpr int kBrightnessStep = 5;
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
EncoderButton encoderButton;
AdditionalMenu additionalMenu;
VolumeAcceleration volumeAcceleration;
int currentStation = kStartupStation;
char playbackStatus[20] = "starting";
bool wifiConnected = false, haveState = false, connected = false;
int wifiRssi = -127;
uint32_t sequence = 0, lastState = 0, lastQuery = 0, lastPreviewSent = 0;
uint32_t previewId = 0, volumeChanged = 0, lastRender = 0;
uint32_t lastVolumeSent = 0;
uint32_t lastEqSent = 0;
int previewStation = -1;
bool fullDirty = true, infoDirty = true, volumeDirty = true, volumeEmphasis = false;
bool tuningSelectionDirty = false;
bool eqAvailable = false, eqActive = false;
EqualizerSettings desiredEq;
bool brightnessAvailable = false;
int desiredBrightness = kMaxBrightness;
struct DisplayTrack {
  char title[kTitleBytes] = {}, artist[kArtistBytes] = {}, status[16] = "loading";
  uint32_t receivedAt = 0, ageAtReceipt = 0;
} trackCache[kStationCount];
struct Pending {
  uint32_t id = 0, sentAt = 0;
  int value = 0;
  unsigned tries = 0;
} pendingVolume, pendingSelect, pendingEq, pendingBrightness;

uint8_t encoderState() {
  return ((GPIOA->IDR & GPIO_PIN_8) ? 2 : 0) | ((GPIOC->IDR & GPIO_PIN_9) ? 1 : 0);
}
void encoderChanged() {
  const uint8_t state = encoderState();
  const int8_t detent = encoder.update(state);
  const uint32_t timestamp = micros();
  if (detent && !encoderEvents.push({timestamp, detent})) ++encoderQueueDropped;
}
uint32_t nextId() { if (++sequence == 0) ++sequence; return sequence; }
void send(JsonDocument &doc) { serializeJson(doc, link); link.write('\n'); }
void simple(const char *type) {
  StaticJsonDocument<128> doc;
  doc["v"] = kProtocolVersion; doc["type"] = type; doc["id"] = nextId(); send(doc);
}
void transmitPending(Pending &pending, const char *type) {
  StaticJsonDocument<JSON_OBJECT_SIZE(4) + JSON_ARRAY_SIZE(EqualizerSettings::kBands)> doc;
  doc["v"] = kProtocolVersion; doc["type"] = type; doc["id"] = pending.id;
  if (!strcmp(type, "volume") || !strcmp(type, "set_brightness")) doc["value"] = pending.value;
  else if (!strcmp(type, "set_eq")) writeEqualizer(doc, desiredEq);
  else doc["station"] = kStations[pending.value].id;
  send(doc); pending.sentAt = millis(); ++pending.tries;
  if (!strcmp(type, "volume")) lastVolumeSent = pending.sentAt;
  else if (!strcmp(type, "set_eq")) lastEqSent = pending.sentAt;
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
      EqualizerSettings reportedEq;
      eqAvailable = readEqualizer(doc["eq"], reportedEq);
      eqActive = eqAvailable && !reportedEq.flat();
      if (!eqAvailable) {
        additionalMenu.stopEditing();
        pendingEq.id = 0;
      } else if (!pendingEq.id) {
        desiredEq = reportedEq;
      }
      if (!pendingSelect.id || pendingSelect.value == station) {
        if (station != currentStation) { currentStation = station; fullDirty = true; }
        if (strcmp(playbackStatus, doc["status"])) { copyText(playbackStatus, doc["status"]); infoDirty = true; }
      }
      if (!pendingVolume.id && controls.desiredVolume != doc["volume"].as<int>()) {
        controls.desiredVolume = doc["volume"]; volumeDirty = true;
      }
      if (wifiConnected != doc["wifi"].as<bool>()) { wifiConnected = doc["wifi"]; infoDirty = true; }
      copyText(about.wifiName, doc["ssid"] | (wifiConnected ? "Unavailable" : "Disconnected"));
      copyText(about.ip, doc["ip"] | "Unavailable");
      copyText(about.mac, doc["mac"] | "Unavailable");
      const int brightness = doc["brightness"] | 0;
      brightnessAvailable = doc["brightness"].is<int>() && validBrightness(brightness);
      if (!brightnessAvailable) pendingBrightness.id = 0;
      else if (!pendingBrightness.id && brightness != desiredBrightness) {
        desiredBrightness = brightness;
        screen.setBrightness(desiredBrightness);
      }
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
      if (id && id == pendingEq.id) pendingEq.id = 0;
      if (id && id == pendingBrightness.id) pendingBrightness.id = 0;
      if (!strcmp(type, "error")) { simple("get_state"); infoDirty = true; }
    }
  }
}

// The bundled GFX font is ASCII. Preserve UTF-8 on UART, show one '?' per
// unsupported codepoint rather than rendering each UTF-8 byte as a glyph.
void label(int x, int y, const char *text, uint8_t size = 2, uint16_t color = kWhite,
           uint16_t background = kBg) {
  fields.label(x, y, text, size, color, background);
}
void wrapped(int x, int y, const char *source, unsigned columns, unsigned rows, uint8_t size,
             uint16_t color = kWhite, uint16_t background = kBg) {
  fields.wrapped(x, y, std::min(int(screen.width()) - x, int(columns * 6 * size)), source, rows, size, color, background);
}
bool isStale(const DisplayTrack &track) {
  return !strcmp(track.status, "stale") ||
         uint64_t(track.ageAtReceipt) + uint32_t(millis() - track.receivedAt) >= kMetadataStaleMs;
}

void field(Field id, int x, int y, int w, int h, const char *text,
           unsigned rows = 1,
           uint16_t color = kWhite, uint16_t background = kBg) {
  fields.text(id, x, y, w, h, text, rows, color, background);
}
void drawCover(int station, int x, int y, uint8_t step = 1) {
  if (paintedVolumePopup) return;
  if (paintedCover == station) return;
  const auto *art = station >= 0 ? stationArtwork(kStations[station].id) : nullptr;
  if (art) screen.blitRgb565(x, y, 128, 128, art, step);
  else fields.placeholder(x, y, 128 / step, kAmber, kBg);
  paintedCover = station;
}
void newLayout() {
  fields.invalidate(); paintedCover = paintedVolume = -2;
  paintedTrackTitleHeight = -1;
  paintedVolumePopup = false;
  paintedCountdown = -1;
  paintedWifiSignal = -2;
  paintedEqActive = false;
}
void drawTrackFields(bool tuning, const char *title, const char *artist,
                     bool hasTrack, bool stale) {
  const Field titleId = tuning ? Field::TuningTitle : Field::Title;
  const int titleHeight = fields.textHeight(titleId, title, 316, typography::kBodyHeight, 2);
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
  field(titleId, 152, typography::kListenTitleY, 316, titleHeight, title, 2, hasTrack ? kWhite : kDim);
  field(tuning ? Field::TuningArtist : Field::Artist, 152, artistY, 316, typography::kBodyHeight, artist, 2, kDim);
  field(tuning ? Field::TuningStale : Field::Stale, 152, staleY, 316, 8, stale ? "Last known track info" : "", 1, kAmber);
}
void drawTuningSelection() {
  char counter[16];
  snprintf(counter, sizeof(counter), "%02d / %02d", controls.candidate + 1, kStationCount);
  field(Field::Counter, 320, 10, 108, typography::kHeaderHeight, counter, 1, kBlack, kAmber);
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
  field(Field::Footer, 16, 296, 448, typography::kFooterHeight, "PRESS Confirm   HOLD Menu   TURN Browse");
  drawTuningSelection();
}

void drawTuningInfo() {
  field(Field::TuningStation, 152, 50, 316, typography::kHeaderHeight, kStations[controls.candidate].name);
  field(Field::TuningDescription, 16, typography::kDescriptionY, 448, typography::kDescriptionHeight, kStationDescriptions[controls.candidate], 3, kDescription);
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
  field(Field::Status, kStatusX, kHeaderY, kStatusWidth, typography::kHeaderHeight,
        connected ? statusLabel() : "", 1, kAmber);
  field(Field::Station, 152, 50, 316, typography::kHeaderHeight, connected ? kStations[currentStation].name : haveState ? "Player link lost" : "Starting radio...", 1, connected ? kWhite : kAmber);
  const auto &track = trackCache[currentStation];
  const bool hasTrack = track.title[0] || track.artist[0];
  const char *title = !connected ? "Waiting for ESP32 connection" :
      hasTrack ? (track.title[0] ? track.title : "Title unavailable") :
      !strcmp(track.status, "unavailable") ? "Track info unavailable" : "Loading track info...";
  const char *artist = !connected ? (haveState ? "Audio may still be playing" : "Playback starts automatically") :
      hasTrack ? (track.artist[0] ? track.artist : "Artist unavailable") : "";
  if (!(connected && volumeEmphasis)) {
    drawTrackFields(false, title, artist, connected && hasTrack, connected && hasTrack && isStale(track));
    field(Field::Description, 16, typography::kDescriptionY, 448, typography::kDescriptionHeight, connected || haveState ? kStationDescriptions[currentStation] : "", 3, kDescription);
  }
  if (connected) {
    field(Field::Footer, 16, 296, 160, typography::kFooterHeight, "HOLD Menu");
    field(Field::FooterRight, 176, 296, 288, typography::kFooterHeight, "PRESS Tune   TURN Volume");
  } else {
    field(Field::Footer, 16, 296, 448, typography::kFooterHeight, "Waiting for player connection");
    fields.invalidate(Field::FooterRight);
  }
}
void drawEqStatus() {
  if (eqActive == paintedEqActive) return;
  fields.equalizerStatus(kEqStatusX, kHeaderY, kEqStatusWidth, eqActive, kAmber, kBg);
  paintedEqActive = eqActive;
}

void drawVolume() {
  if (controls.tuning) return;
  const int volume = connected ? controls.desiredVolume : -1;
  char text[20] = {};
  if (connected) snprintf(text, sizeof(text), volume ? "VOL %d%%" : "MUTED", volume);
  field(Field::Volume, kVolumeX, kHeaderY, kVolumeWidth, typography::kHeaderHeight,
        text, 1, volumeEmphasis ? kAmber : kWhite);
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

    } else if (newWidth != oldWidth) {
      // Patch just the changing edge; never blank the existing filled section.
      if (newWidth > oldWidth) screen.fillRect(x + oldWidth, kPopupY + 52, newWidth - oldWidth, 16, kAmber);
      else screen.fillRect(x + newWidth, kPopupY + 52, oldWidth - newWidth, 16, 0x39C7);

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
void drawMenu(int menu, uint32_t now) {
  const int item = additionalMenu.activeItem();
  const bool entering = item != paintedItem;
  switch (item) {
    case AdditionalMenu::Equalizer: {
      const auto view = additionalMenu.equalizerView(eqAvailable, desiredEq);
      if (entering || view.selection != paintedEqView.selection ||
          view.editing != paintedEqView.editing || view.available != paintedEqView.available ||
          view.settings != paintedEqView.settings) {
        fields.equalizerMenu(view, entering ? nullptr : &paintedEqView);
        paintedEqView = view;
      }
      break;
    }
    case AdditionalMenu::Lighting: {
      const int brightness = brightnessAvailable ? desiredBrightness : -1;
      if (entering || brightness != paintedBrightness)
        fields.lightingMenu(brightness, entering || (brightness < 0) != (paintedBrightness < 0));
      paintedBrightness = brightness;
      break;
    }
    case AdditionalMenu::About:
      fields.aboutMenu(about, entering ? nullptr : &paintedAbout);
      paintedAbout = about;
      break;
    default: {
      const int seconds = additionalMenu.secondsRemaining(now);
      if (entering || menu != paintedMenu || seconds != paintedMenuSeconds) {
        fields.additionalMenu(menu, entering ? -1 : paintedMenu, seconds);
        paintedMenuSeconds = seconds;
      }
      break;
    }
  }
  paintedItem = item;
  paintedMenu = menu;
}

void render() {
  const uint32_t now = millis();
  if (now - lastRender < 40) return;
  const int menu = additionalMenu.selection();
  if (menu >= 0 && paintedMenu >= 0) {
    if (!tuningLayout) drawEqStatus();
    drawMenu(menu, now);
    lastRender = now;
    return;
  }
  const bool tuning = connected && controls.tuning;
  const int countdown = tuning ? countdownWidth(now) : -1;
  const bool countdownDirty = tuning && countdown != paintedCountdown;
  const bool eqDirty = !tuning && eqActive != paintedEqActive;
  static uint32_t lastAgeCheck = 0;
  if (now - lastAgeCheck >= 1000) { lastAgeCheck = now; infoDirty = true; }
  if (!(fullDirty || tuningSelectionDirty || infoDirty || volumeDirty || countdownDirty || eqDirty ||
        menu != paintedMenu)) return;
  lastRender = now;
  const bool changedLayout = !haveLayout || tuningLayout != tuning || paintedMenu >= 0;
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
  if (!tuning) drawEqStatus();
  drawWifiSignal();
  if (tuning) drawTuningCountdown(countdown);
  fullDirty = infoDirty = volumeDirty = false;
  tuningSelectionDirty = false;
  if (menu >= 0) drawMenu(menu, now);
  else {
    paintedMenu = paintedMenuSeconds = -1;
    paintedItem = -1;
  }
}

void handleTap(uint32_t now) {
  volumeAcceleration.reset();
  volumeEmphasis = false; volumeDirty = true;
  if (!controls.tuning) {
    controls.enter(currentStation, now);
    previewId = 0; previewStation = -1;
  } else {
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

void handleEncoder() {
  const uint32_t now = millis();
  const ButtonEvent gesture = encoderButton.update(digitalRead(PC8) == LOW, now);
  if (gesture == ButtonEvent::Pressed && additionalMenu.visible()) additionalMenu.touch(now);
  if (gesture == ButtonEvent::Hold) {
    volumeAcceleration.reset();
    volumeEmphasis = false; volumeDirty = true;
    if (additionalMenu.activeItem() >= 0) additionalMenu.back(now);
    else additionalMenu.open(now);
  }
  EncoderEvent event;
  for (unsigned count = 0; count < EncoderEvents::kCapacity && encoderEvents.pop(event); ++count) {
    const int direction = event.detent * SOMAPLAYER_ENCODER_DIRECTION;
    const int item = additionalMenu.activeItem();
    if (item >= 0) {
      additionalMenu.touch(now);
      if (item == AdditionalMenu::Equalizer && eqAvailable && additionalMenu.turnEqualizer(direction, now, desiredEq))
        pendingEq = {nextId(), 0, 0, 0};
      if (item == AdditionalMenu::Lighting && brightnessAvailable) {
        const int brightness = std::clamp(desiredBrightness + direction * kBrightnessStep, kMinBrightness, kMaxBrightness);
        if (brightness != desiredBrightness) {
          desiredBrightness = brightness;
          screen.setBrightness(brightness);
          pendingBrightness = {nextId(), now, brightness, 0};
        }
      }
      continue;
    }
    if (additionalMenu.visible()) { additionalMenu.turn(direction, now); continue; }
    if (!connected) { volumeAcceleration.reset(); continue; }
    controls.turnDetent(direction, event.micros, now, volumeAcceleration);
    if (controls.tuning) { previewId = 0; previewStation = -1; tuningSelectionDirty = true; }
    else { volumeChanged = now; volumeEmphasis = true; volumeDirty = true; queueVolume(); }
  }
  if (gesture == ButtonEvent::Tap) {
    const int item = additionalMenu.activeItem();
    if (item == AdditionalMenu::Equalizer) {
      additionalMenu.touch(now);
      if (eqAvailable && additionalMenu.pressEqualizer(now, desiredEq)) pendingEq = {nextId(), 0, 0, 0};
    } else if (item >= 0) additionalMenu.back(now);
    else if (additionalMenu.visible()) additionalMenu.openSelected(now);
    else if (connected) handleTap(now);
  }
  if (additionalMenu.idle(now) && !encoderButton.awaitingPress()) {
    additionalMenu.close();
    if (controls.tuning) controls.lastActivity = now;
  }
  if (!additionalMenu.visible() && controls.expire(now)) { volumeAcceleration.reset(); stopPreview(); fullDirty = true; }
  if (volumeEmphasis && now - volumeChanged >= kVolumePopupMs) { volumeEmphasis = false; volumeDirty = true; }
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
  encoder.reset(encoderState(), SOMAPLAYER_ENCODER_DETENT_STATE);
  attachInterrupt(digitalPinToInterrupt(PA8), encoderChanged, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PC9), encoderChanged, CHANGE);
  link.begin(115200); screen.setTextWrap(false);
  knobLeds.begin();
  beginStationArtwork();
  screen.begin();
  simple("cancel_preview"); simple("get_state"); render();
}
void loop() {
  receive();
  if (connected && millis() - lastState >= 6000) {
    connected = false; controls.tuning = false; previewId = 0;
    pendingVolume.id = pendingSelect.id = pendingEq.id = 0; fullDirty = true;
    pendingBrightness.tries = 0;
    brightnessAvailable = false;
    about = {};
    eqAvailable = eqActive = false;
    additionalMenu.stopEditing();
    volumeAcceleration.reset();
  }
  handleEncoder();
  if (millis() - lastQuery >= 2000) { lastQuery = millis(); simple("get_state"); }
  if (connected) {
    if (pendingVolume.id && !pendingVolume.tries && millis() - lastVolumeSent >= 50) transmitPending(pendingVolume, "volume");
    if (eqAvailable && pendingEq.id && !pendingEq.tries && millis() - lastEqSent >= 50)
      transmitPending(pendingEq, "set_eq");
    if (brightnessAvailable && pendingBrightness.id && !pendingBrightness.tries &&
        (additionalMenu.activeItem() != AdditionalMenu::Lighting || millis() - pendingBrightness.sentAt >= kBrightnessSaveDelayMs))
      transmitPending(pendingBrightness, "set_brightness");
    retry(pendingVolume, "volume"); retry(pendingSelect, "select");
    retry(pendingEq, "set_eq");
    retry(pendingBrightness, "set_brightness");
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
