#include "WifiConsole.h"
#include "UsbWifiConfig.h"
#include "CrlfPrint.h"
#include <WiFi.h>
#include <Preferences.h>
#include <esp_wifi.h>
#include <atomic>
#include <freertos/semphr.h>

namespace player {
namespace {
using usbwifi::Profile;
enum class Stage { Command, Ssid, Password, Forget, Busy };
enum class Request { None, Apply, Cancel, Forget, Save, Reconnect, Scan };
enum class Notice { None, Connected, Failed, Cancelled, Forgotten, Saved, StorageError, ScanReady, ScanFailed, NotConnected };
enum class Source { None, Compiled, Saved, Session };
struct AccessPoint { char ssid[33]; int rssi; int security; };
portMUX_TYPE mutex = portMUX_INITIALIZER_UNLOCKED;
std::atomic<bool> interactive{false};
std::atomic<bool> terminalActive{false};
std::atomic<bool> updateRequested{false}, updateActive{false};
Profile active, trial, requested;
Preferences storage;
bool haveActive = false, haveTrial = false, trialStarted = false, scanning = false, scanStarted = false;
bool storageReady = false, publishedConfigured = false;
uint32_t nextConnect = 0, trialDeadline = 0, scanDeadline = 0;
int scanError = 0;
Request request = Request::None;
Notice notice = Notice::None;
Source source = Source::None;
AccessPoint aps[16] = {};
int apCount = 0;
char publishedSsid[33] = {}, enteredSsid[33] = {};
usbwifi::Line input;
Stage stage = Stage::Command;

class TerminalOutput final : public Print {
 public:
  void begin() { writer_ = xSemaphoreCreateMutex(); }
  size_t write(uint8_t byte) override { return write(&byte, 1); }
  size_t write(const uint8_t *data, size_t length) override {
    if (writer_) xSemaphoreTake(writer_, portMAX_DELAY);
    const size_t result = output_.write(data, length);
    if (writer_) xSemaphoreGive(writer_);
    return result;
  }
  size_t diagnostic(const uint8_t *data, size_t length) {
    if (writer_) xSemaphoreTake(writer_, portMAX_DELAY);
    if (!terminalActive.load()) {
      for (size_t i = 0; i < length; ++i) {
        output_.write(data[i]);
        if (data[i] == '\n') output_.print("Press enter to enter terminal\r\n");
      }
    }
    if (writer_) xSemaphoreGive(writer_);
    return length;
  }
  void enter() {
    if (writer_) xSemaphoreTake(writer_, portMAX_DELAY);
    terminalActive.store(true);
    output_.print("\r\nType help for commands list\r\nsoma> ");
    if (writer_) xSemaphoreGive(writer_);
  }
 private:
  CrlfPrint output_{Serial};
  SemaphoreHandle_t writer_ = nullptr;
} terminal;

class QuietLog final : public Print {
 public:
  size_t write(uint8_t byte) override { return terminal.diagnostic(&byte, 1); }
  size_t write(const uint8_t *data, size_t length) override {
    return terminal.diagnostic(data, length);
  }
} log;

void publish() {
  portENTER_CRITICAL(&mutex);
  publishedConfigured = haveActive;
  std::memcpy(publishedSsid, active.ssid, sizeof(publishedSsid));
  portEXIT_CRITICAL(&mutex);
}
void post(Notice value) {
  portENTER_CRITICAL(&mutex); notice = value; portEXIT_CRITICAL(&mutex);
}
bool enqueue(Request value, const Profile *profile = nullptr) {
  portENTER_CRITICAL(&mutex);
  const bool accepted = request == Request::None || value == Request::Cancel;
  if (accepted) {
    usbwifi::wipe(&requested, sizeof(requested));
    if (profile) requested = *profile;
    request = value;
  }
  portEXIT_CRITICAL(&mutex);
  if (!accepted) terminal.println("Busy; try again shortly.");
  return accepted;
}
bool persist(const Profile &profile) {
  if (!storageReady || storage.putBytes("wifi", &profile, sizeof(profile)) != sizeof(profile)) return false;
  Profile check;
  const bool verified = storage.getBytes("wifi", &check, sizeof(check)) == sizeof(check) &&
                        !std::memcmp(&check, &profile, sizeof(check));
  usbwifi::wipe(&check, sizeof(check));
  return verified;
}
void setStage(Stage value) {
  stage = value; interactive.store(value != Stage::Command); input.clear();
}
void finish() {
  usbwifi::wipe(enteredSsid, sizeof(enteredSsid));
  setStage(Stage::Command);
}
void printSsid(const char *ssid) {
  for (const auto *p = reinterpret_cast<const uint8_t *>(ssid); *p; ++p)
    terminal.write(*p >= 32 && *p != 127 ? *p : '?');
}
void printStatus() {
  char ssid[33]; bool configured; Source origin;
  portENTER_CRITICAL(&mutex);
  configured = publishedConfigured; origin = source;
  std::memcpy(ssid, publishedSsid, sizeof(ssid));
  portEXIT_CRITICAL(&mutex);
  terminal.printf("Wi-Fi: %s; credentials: %s\r\n", WiFi.status() == WL_CONNECTED ? "connected" : "disconnected",
                !configured ? "not configured" : origin == Source::Saved ? "saved on ESP32" :
                origin == Source::Compiled ? "compiled fallback" : "session only (not saved)");
  if (configured) { terminal.print("Network: "); printSsid(ssid); terminal.println(); }
  if (WiFi.status() == WL_CONNECTED)
    terminal.printf("IP: %s; signal: %d dBm\r\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
}
void help() {
  terminal.println("Commands: wifi, scan, status, save, reconnect, forget, cancel, help, exit, update-display");
  terminal.println("wifi: enter a 2.4 GHz SSID and masked password; saves only after connecting.");
  terminal.println("save: save the current working connection. forget: remove it (asks YES).");
  terminal.println("Ctrl-C/Esc cancels entry. Backspace edits. Blank password selects an open network.");
  terminal.println("exit: leave terminal and resume diagnostics. Playback continues in terminal mode.");
  terminal.println("update-display: firmware uploader bridge; requires installed display bootloader.");
}
void cancel() {
  if (stage == Stage::Busy) { enqueue(Request::Cancel); terminal.println("Cancelling..."); }
  else { terminal.println("Cancelled; previous Wi-Fi unchanged."); finish(); }
}
void processLine() {
  const char *text = input.text();
  if (stage == Stage::Ssid) {
    if (!input.length()) { cancel(); return; }
    if (!usbwifi::validSsid(text, input.length())) { terminal.print("SSID must be 1-32 bytes. SSID: "); return; }
    std::memcpy(enteredSsid, text, input.length() + 1);
    setStage(Stage::Password);
    terminal.print("Password (masked; Enter for open): "); return;
  }
  if (stage == Stage::Password) {
    if (!usbwifi::validPassword(text, input.length())) {
      terminal.print("Use 8-63 bytes, 64 hex digits, or blank for open. Password: "); return;
    }
    Profile candidate;
    std::memcpy(candidate.ssid, enteredSsid, sizeof(candidate.ssid));
    std::memcpy(candidate.password, text, input.length() + 1);
    if (enqueue(Request::Apply, &candidate)) {
      setStage(Stage::Busy); terminal.println("Trying Wi-Fi... saves after connection. Type cancel to stop.");
    }
    usbwifi::wipe(&candidate, sizeof(candidate)); return;
  }
  if (stage == Stage::Forget) {
    if (!strcmp(text, "YES")) {
      if (enqueue(Request::Forget)) { setStage(Stage::Busy); terminal.println("Forgetting Wi-Fi..."); }
    } else cancel();
    return;
  }
  if (!strcmp(text, "cancel")) { cancel(); return; }
  if (!strcmp(text, "status")) { printStatus(); return; }
  if (!strcmp(text, "help") || !strcmp(text, "?")) { help(); return; }
  if (!strcmp(text, "exit")) {
    if (stage == Stage::Busy && !enqueue(Request::Cancel)) return;
    finish();
    terminal.println("Leaving terminal. Diagnostics resumed.");
    terminal.println("Press enter to enter terminal");
    terminalActive.store(false);
    return;
  }
  if (stage == Stage::Busy) { terminal.println("Working; use status or cancel."); return; }
  if (!strcmp(text, "update-display")) {
    setStage(Stage::Busy); updateActive.store(true); updateRequested.store(true);
    terminal.println("Preparing display update bridge...");
  } else if (!strcmp(text, "wifi")) {
    setStage(Stage::Ssid); terminal.print("Wi-Fi setup (audio pauses). SSID: ");
  } else if (!strcmp(text, "scan")) {
    if (enqueue(Request::Scan)) { setStage(Stage::Busy); terminal.println("Scanning 2.4 GHz networks..."); }
  } else if (!strcmp(text, "save")) {
    if (enqueue(Request::Save)) terminal.println("Saving the current working network...");
  } else if (!strcmp(text, "reconnect")) {
    if (enqueue(Request::Reconnect)) terminal.println("Reconnect requested.");
  } else if (!strcmp(text, "forget")) {
    setStage(Stage::Forget); terminal.print("Type YES to forget saved Wi-Fi, or Enter to cancel: ");
  } else if (input.length()) terminal.println("Unknown command. Type help.");
}
void restore(uint32_t now) {
  haveTrial = trialStarted = false; usbwifi::wipe(&trial, sizeof(trial));
  WiFi.disconnect(false, false); nextConnect = now + 300;
}
void beginProfile(const Profile &profile) {
  // A supplied password must not silently connect to an open AP with the same
  // name. Only an explicitly blank password permits open-network association.
  WiFi.setMinSecurity(profile.password[0] ? WIFI_AUTH_WPA_PSK : WIFI_AUTH_OPEN);
  WiFi.begin(profile.ssid, profile.password);
}
}

Print &wifiLog() { return log; }
bool wifiSetupActive() { return interactive.load() || updateActive.load(); }
bool takeDisplayUpdateRequest() { return updateRequested.exchange(false); }
void finishDisplayUpdate() {
  updateActive.store(false); finish();
  terminal.println("Display update bridge closed; playback resumes."); terminal.print("soma> ");
}
bool wifiCredentialsAvailable() {
  portENTER_CRITICAL(&mutex); const bool result = publishedConfigured; portEXIT_CRITICAL(&mutex); return result;
}
void wifiConsoleBegin(const char *fallbackSsid, const char *fallbackPassword) {
  terminal.begin();
  storageReady = storage.begin("somaplayer", false);
  const bool exists = storageReady && storage.isKey("wifi");
  if (exists) {
    Profile saved;
    if (storage.getBytesLength("wifi") == sizeof(saved) && storage.getBytes("wifi", &saved, sizeof(saved)) == sizeof(saved) &&
        usbwifi::validProfile(saved) && saved.mode == 1) {
      active = saved; haveActive = true; source = Source::Saved;
    }
    usbwifi::wipe(&saved, sizeof(saved));
  } else if (strcmp(fallbackSsid, "YOUR_WIFI_SSID") && strcmp(fallbackPassword, "YOUR_WIFI_PASSWORD") &&
             usbwifi::validSsid(fallbackSsid, strlen(fallbackSsid)) &&
             usbwifi::validPassword(fallbackPassword, strlen(fallbackPassword))) {
    std::memcpy(active.ssid, fallbackSsid, strlen(fallbackSsid) + 1);
    std::memcpy(active.password, fallbackPassword, strlen(fallbackPassword) + 1);
    haveActive = true; source = Source::Compiled;
  }
  publish();
  terminal.println("USB Wi-Fi console ready at 115200 baud.");
  if (!storageReady) terminal.println("Wi-Fi storage unavailable; changes cannot be saved.");
  if (!haveActive) terminal.println("Wi-Fi not configured. Enter terminal and type wifi to set it up.");
  terminal.println("Press enter to enter terminal");
}
void wifiConsolePoll() {
  Notice result;
  portENTER_CRITICAL(&mutex); result = notice; notice = Notice::None; portEXIT_CRITICAL(&mutex);
  if (result != Notice::None && terminalActive.load()) {
    switch (result) {
      case Notice::Connected: terminal.println("Connected. Wi-Fi saved; playback resumes."); break;
      case Notice::Failed: terminal.println("Connection failed. Check password/signal. Previous Wi-Fi retained; type wifi to retry."); break;
      case Notice::Cancelled: terminal.println("Cancelled; restoring previous Wi-Fi."); break;
      case Notice::Forgotten: terminal.println("Wi-Fi forgotten. Type wifi to configure; compiled fallback is disabled."); break;
      case Notice::Saved: terminal.println("Current working Wi-Fi saved for future boots."); break;
      case Notice::StorageError: terminal.println("Could not confirm Wi-Fi saved; check status before rebooting."); break;
      case Notice::NotConnected: terminal.println("No current working Wi-Fi connection to save."); break;
      case Notice::ScanFailed: terminal.printf("Scan failed (code %d); previous Wi-Fi will reconnect.\r\n", scanError); break;
      case Notice::ScanReady:
        if (!apCount) terminal.println("No visible networks found.");
        for (int i = 0; i < apCount; ++i) {
          AccessPoint ap;
          portENTER_CRITICAL(&mutex); ap = aps[i]; portEXIT_CRITICAL(&mutex);
          terminal.printf("%2d  %4d dBm  %s  ", i + 1, ap.rssi, ap.security == WIFI_AUTH_OPEN ? "open" :
                        ap.security == WIFI_AUTH_WPA2_ENTERPRISE ? "enterprise" : "protected");
          printSsid(ap.ssid); terminal.println();
        }
        terminal.println("Scan complete. Use wifi and enter the chosen SSID."); break;
      default: break;
    }
    if (stage == Stage::Busy) finish();
    if (stage == Stage::Command) terminal.print("soma> ");
  }
  unsigned budget = 256;
  while (Serial.available() && budget--) {
    const uint8_t byte = Serial.read();
    const size_t before = input.length();
    const auto event = input.push(byte);
    if (!terminalActive.load()) {
      input.clear();
      if (event == usbwifi::InputEvent::Line) terminal.enter();
      continue;
    }
    if (event == usbwifi::InputEvent::Cancel) {
      terminal.println(); cancel(); if (stage == Stage::Command) terminal.print("soma> ");
    }
    else if (event == usbwifi::InputEvent::Overflow) { terminal.println("\r\nInput too long; enter the line again."); input.clear(); }
    else if (event == usbwifi::InputEvent::Line) {
      terminal.println(); processLine(); input.clear();
      if (stage == Stage::Command && terminalActive.load()) terminal.print("soma> ");
    } else if (input.length() > before) terminal.write(stage == Stage::Password ? '*' : byte);
    else if (input.length() < before) {
      const size_t erase = stage == Stage::Password ? before - input.length() : 1;
      for (size_t i = 0; i < erase; ++i) terminal.print("\b \b");
    }
  }
}

void wifiNetworkTick(uint32_t now) {
  Request job; Profile candidate;
  portENTER_CRITICAL(&mutex);
  job = request; request = Request::None;
  if (job == Request::Apply) candidate = requested;
  usbwifi::wipe(&requested, sizeof(requested));
  portEXIT_CRITICAL(&mutex);
  if (job == Request::Apply) {
    trial = candidate; usbwifi::wipe(&candidate, sizeof(candidate));
    haveTrial = true; trialStarted = false;
    WiFi.disconnect(false, false); nextConnect = now + 300; trialDeadline = now + 22000;
  } else if (job == Request::Cancel) {
    if (scanning) { esp_wifi_scan_stop(); WiFi.scanDelete(); scanning = scanStarted = false; }
    restore(now); post(Notice::Cancelled);
  } else if (job == Request::Forget) {
    Profile forgotten; forgotten.mode = 2;
    if (persist(forgotten)) {
      restore(now); active = Profile(); haveActive = false;
      portENTER_CRITICAL(&mutex); source = Source::None; portEXIT_CRITICAL(&mutex);
      publish(); post(Notice::Forgotten);
    } else post(Notice::StorageError);
  } else if (job == Request::Save) {
    if (!haveActive || WiFi.status() != WL_CONNECTED || WiFi.SSID() != active.ssid) post(Notice::NotConnected);
    else if (persist(active)) {
      portENTER_CRITICAL(&mutex); source = Source::Saved; portEXIT_CRITICAL(&mutex);
      post(Notice::Saved);
    } else post(Notice::StorageError);
  } else if (job == Request::Reconnect) {
    restore(now);
  } else if (job == Request::Scan) {
    // Scans can be rejected while the station is associating. Setup already
    // pauses audio; briefly disconnect so the scan has exclusive radio access.
    WiFi.disconnect(false, false);
    scanning = true; scanStarted = false; scanError = 0;
    nextConnect = now + 300; scanDeadline = now + 18000;
  }

  if (scanning) {
    if (!scanStarted) {
      if (int32_t(now - scanDeadline) >= 0) {
        scanning = false; scanError = -10; nextConnect = now + 300; post(Notice::ScanFailed);
      } else if (int32_t(now - nextConnect) >= 0 && WiFi.status() != WL_CONNECTED) {
        scanError = WiFi.scanNetworks(true, true, false, 500);
        scanStarted = scanError == WIFI_SCAN_RUNNING;
        if (!scanStarted) { scanning = false; WiFi.scanDelete(); nextConnect = now + 300; post(Notice::ScanFailed); }
      }
      return;
    }
    const int count = WiFi.scanComplete();
    if (count >= 0) {
      int used = 0;
      for (int i = 0; i < count; ++i) {
        const String ssid = WiFi.SSID(i);
        if (!ssid.length() || ssid.length() > 32) continue;
        AccessPoint ap{}; memcpy(ap.ssid, ssid.c_str(), ssid.length());
        ap.rssi = WiFi.RSSI(i); ap.security = WiFi.encryptionType(i);
        int position = 0;
        while (position < used && aps[position].rssi >= ap.rssi) ++position;
        if (position >= 16) continue;
        if (used < 16) ++used;
        for (int j = used - 1; j > position; --j) aps[j] = aps[j - 1];
        aps[position] = ap;
      }
      portENTER_CRITICAL(&mutex); apCount = used; portEXIT_CRITICAL(&mutex);
      WiFi.scanDelete(); scanning = scanStarted = false; nextConnect = now + 300; post(Notice::ScanReady);
    } else if (count != WIFI_SCAN_RUNNING || int32_t(now - scanDeadline) >= 0) {
      scanError = count; esp_wifi_scan_stop(); WiFi.scanDelete(); scanning = scanStarted = false;
      nextConnect = now + 300; post(Notice::ScanFailed);
    }
    return;
  }
  if (haveTrial) {
    if (!trialStarted && int32_t(now - nextConnect) >= 0 && WiFi.status() != WL_CONNECTED) {
      beginProfile(trial); trialStarted = true;
    }
    if (trialStarted && WiFi.status() == WL_CONNECTED && WiFi.SSID() == trial.ssid) {
      active = trial; haveActive = true;
      const bool saved = persist(active);
      portENTER_CRITICAL(&mutex); source = saved ? Source::Saved : Source::Session; portEXIT_CRITICAL(&mutex);
      publish(); haveTrial = trialStarted = false; usbwifi::wipe(&trial, sizeof(trial));
      post(saved ? Notice::Connected : Notice::StorageError);
    } else if (int32_t(now - trialDeadline) >= 0) { restore(now); post(Notice::Failed); }
    return;
  }
  if (haveActive && WiFi.status() != WL_CONNECTED && int32_t(now - nextConnect) >= 0) {
    beginProfile(active); nextConnect = now + 20000;
  }
}
}
