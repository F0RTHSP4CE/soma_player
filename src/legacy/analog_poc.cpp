#include <Arduino.h>
#include "CrlfPrint.h"
#include <WiFi.h>
#include <driver/i2s.h>

#include <AudioFileSourceBuffer.h>
#include <AudioFileSourceHTTPStream.h>
#include <AudioGeneratorMP3.h>
#include <AudioOutputI2S.h>

#include <cstring>
#include <memory>

#if __has_include("wifi_credentials.h")
#include "wifi_credentials.h"
#else
#include "wifi_credentials.example.h"
#endif

#if !CONFIG_IDF_TARGET_ESP32
#error "This POC requires the original ESP32 with its built-in DAC."
#endif

namespace {
CrlfPrint audioTerminal(Serial);
constexpr char kStationUrl[] = "http://ice2.somafm.com/groovesalad-128-mp3";
constexpr uint8_t kAmplifierEnablePin = 4;
constexpr uint8_t kBacklightPin = 27;
constexpr float kGain = 0.125f;  // Start quietly; software gain, not amplifier power.
constexpr uint32_t kWifiTimeoutMs = 20000;
constexpr uint32_t kRetryMs = 5000;
constexpr size_t kBufferBytes = 16384;

// ESP8266Audio 1.9.7 leaves its driver installed when stop() clears i2sOn.
// Release it explicitly so reconnecting can safely start a fresh DAC session.
class OnboardDacOutput final : public AudioOutputI2S {
 public:
  OnboardDacOutput() : AudioOutputI2S(0, INTERNAL_DAC) {}

  bool begin() override {
    if (!AudioOutputI2S::begin()) return false;
    // The board's amplifier is wired to DAC2/GPIO26. Leave GPIO25 free.
    if (i2s_set_dac_mode(I2S_DAC_CHANNEL_LEFT_EN) != ESP_OK) {
      stop();
      return false;
    }
    return true;
  }

  bool stop() override {
    if (!i2sOn) return true;
    AudioOutputI2S::stop();
    return i2s_driver_uninstall(I2S_NUM_0) == ESP_OK;
  }
};

OnboardDacOutput output;
uint8_t streamBuffer[kBufferBytes];
std::unique_ptr<AudioFileSourceHTTPStream> stream;
std::unique_ptr<AudioFileSourceBuffer> bufferedStream;
std::unique_ptr<AudioGeneratorMP3> decoder;
uint32_t nextAttemptAt = 0;
uint32_t lastStatsAt = 0;
bool credentialsReady = false;

void setAmplifier(bool enabled) {
  // FM8002E SHUTDOWN: high disables the amplifier, low enables it.
  digitalWrite(kAmplifierEnablePin, enabled ? LOW : HIGH);
}

void statusCallback(void *context, int code, const char *message) {
  Serial.printf("[%s:%d] %s\r\n", static_cast<const char *>(context), code, message);
}

void stopPlayback() {
  setAmplifier(false);
  if (decoder && decoder->isRunning()) decoder->stop();
  decoder.reset();
  output.stop();
  bufferedStream.reset();
  if (stream) stream->close();
  stream.reset();
}

void scheduleRetry() {
  nextAttemptAt = millis() + kRetryMs;
  Serial.println("Retrying in 5 seconds.");
}

bool connectWifi() {
  if (WiFi.status() == WL_CONNECTED) return true;

  Serial.println("Connecting to Wi-Fi (2.4 GHz)...");
  WiFi.disconnect();
  WiFi.begin(kWifiSsid, kWifiPassword);
  const uint32_t startedAt = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startedAt < kWifiTimeoutMs) {
    delay(100);
  }
  if (WiFi.status() != WL_CONNECTED) {
    Serial.printf("Wi-Fi connection failed; status=%d. Check credentials and signal.\r\n",
                  static_cast<int>(WiFi.status()));
    return false;
  }

  Serial.printf("Wi-Fi connected; IP=%s, RSSI=%d dBm\r\n",
                WiFi.localIP().toString().c_str(), WiFi.RSSI());
  return true;
}

bool startPlayback() {
  Serial.printf("Opening Groove Salad: %s\r\n", kStationUrl);
  stream.reset(new AudioFileSourceHTTPStream());
  stream->RegisterStatusCB(statusCallback, const_cast<char *>("HTTP"));
  // Request plain MP3 without ICY metadata. The application owns retries.
  stream->SetReconnect(0, 0);
  if (!stream->open(kStationUrl)) {
    Serial.println("Cannot open the station stream.");
    return false;
  }

  bufferedStream.reset(new AudioFileSourceBuffer(stream.get(), streamBuffer, sizeof(streamBuffer)));
  bufferedStream->RegisterStatusCB(statusCallback, const_cast<char *>("buffer"));
  decoder.reset(new AudioGeneratorMP3());
  decoder->RegisterStatusCB(statusCallback, const_cast<char *>("MP3"));
  output.SetOutputModeMono(true);  // Mix L+R before sending to the mono output.
  output.SetGain(kGain);
  if (!decoder->begin(bufferedStream.get(), &output)) {
    Serial.println("Cannot start MP3 decoder / internal DAC.");
    return false;
  }

  setAmplifier(true);
  lastStatsAt = millis();
  Serial.println("Playback started: internal DAC GPIO26 -> onboard amplifier -> SPEAKER.");
  return true;
}
}  // namespace

void setup() {
  digitalWrite(kAmplifierEnablePin, HIGH);
  pinMode(kAmplifierEnablePin, OUTPUT);
  digitalWrite(kBacklightPin, LOW);
  pinMode(kBacklightPin, OUTPUT);
  // No GUI: leave the LCD/touch/SD unselected and the RGB indicator off.
  for (uint8_t pin : {15, 33, 5, 22, 16, 17}) {
    digitalWrite(pin, HIGH);
    pinMode(pin, OUTPUT);
  }

  Serial.begin(115200);
  delay(300);
  audioLogger = &audioTerminal;
  Serial.println("\r\nSomaPlayer analog playback POC");
  Serial.printf("Free heap at boot: %u bytes\r\n", ESP.getFreeHeap());

  credentialsReady = kWifiSsid[0] != '\0' &&
                     std::strcmp(kWifiSsid, "YOUR_WIFI_SSID") != 0 &&
                     std::strcmp(kWifiPassword, "YOUR_WIFI_PASSWORD") != 0;
  if (!credentialsReady) {
    Serial.println("Set include/wifi_credentials.h, rebuild, and flash again.");
    return;
  }

  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
}

void loop() {
  if (!credentialsReady) {
    delay(250);
    return;
  }

  if (decoder) {
    if (WiFi.status() != WL_CONNECTED || !decoder->isRunning() || !decoder->loop()) {
      Serial.println("Playback interrupted.");
      stopPlayback();
      scheduleRetry();
    } else if (millis() - lastStatsAt >= 10000) {
      lastStatsAt = millis();
      Serial.printf("Playing; heap=%u bytes, buffer=%u bytes, RSSI=%d dBm\r\n",
                    ESP.getFreeHeap(), bufferedStream->getFillLevel(), WiFi.RSSI());
    }
    delay(1);
    return;
  }

  if (static_cast<int32_t>(millis() - nextAttemptAt) < 0) {
    delay(10);
    return;
  }
  if (!connectWifi() || !startPlayback()) {
    stopPlayback();
    scheduleRetry();
  }
}
