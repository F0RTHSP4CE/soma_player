#include <Arduino.h>
#include "CrlfPrint.h"
#include <WiFi.h>

#include <AudioFileSourceBuffer.h>
#include <AudioGeneratorMP3.h>
#include "HttpAudioSource.h"
#ifdef SOMAPLAYER_I2S
#include "I2sAudioOutput.h"
#else
#include "PwmAudioOutput.h"
#endif

#include <cstring>
#include <memory>

#if __has_include("wifi_credentials.h")
#include "wifi_credentials.h"
#else
#include "wifi_credentials.example.h"
#endif

#if !CONFIG_IDF_TARGET_ESP32S3
#error "Select an ESP32-S3 playback environment for this prototype."
#endif

namespace {
CrlfPrint audioTerminal(Serial);
// Fixed station; rotate between published relays after failures.
constexpr const char *kStationUrls[] = {
    "http://ice2.somafm.com/groovesalad-128-mp3",
    "http://ice4.somafm.com/groovesalad-128-mp3",
    "http://ice6.somafm.com/groovesalad-128-mp3",
    "http://ice5.somafm.com/groovesalad-128-mp3",
};
constexpr size_t kRelayCount = sizeof(kStationUrls) / sizeof(kStationUrls[0]);
size_t nextRelay = 0;
constexpr float kGain = 0.1f;  // Start quietly with software attenuation.
constexpr uint32_t kWifiTimeoutMs = 20000;
constexpr uint32_t kRetryMs = 5000;
constexpr size_t kBufferBytes = 16384;

#ifdef SOMAPLAYER_I2S
I2sAudioOutput output(SOMAPLAYER_I2S_BCLK, SOMAPLAYER_I2S_WS, SOMAPLAYER_I2S_DATA);
constexpr const char *kOutputName = "stereo I2S";
#else
constexpr uint8_t kAudioPin = SOMAPLAYER_PWM_PIN;
PwmAudioOutput output(kAudioPin);
constexpr const char *kOutputName = "mono PWM";
#endif
uint8_t streamBuffer[kBufferBytes];
std::unique_ptr<HttpAudioSource> stream;
std::unique_ptr<AudioFileSourceBuffer> bufferedStream;
std::unique_ptr<AudioGeneratorMP3> decoder;
uint32_t nextAttemptAt = 0;
uint32_t lastStatsAt = 0;
bool credentialsReady = false;

void statusCallback(void *context, int code, const char *message) {
  Serial.printf("[%s:%d] %s\r\n", static_cast<const char *>(context), code, message);
}

void stopPlayback() {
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
  const char *stationUrl = kStationUrls[nextRelay];
  nextRelay = (nextRelay + 1) % kRelayCount;
  Serial.printf("Opening Groove Salad: %s\r\n", stationUrl);
  stream.reset(new HttpAudioSource());
  // Request plain MP3 without ICY metadata. The application owns retries.
  if (!stream->open(stationUrl)) {
    Serial.println("Cannot open the station stream.");
    return false;
  }

  bufferedStream.reset(new AudioFileSourceBuffer(stream.get(), streamBuffer, sizeof(streamBuffer)));
  bufferedStream->RegisterStatusCB(statusCallback, const_cast<char *>("buffer"));
  decoder.reset(new AudioGeneratorMP3());
  decoder->RegisterStatusCB(statusCallback, const_cast<char *>("MP3"));
  output.SetGain(kGain);
  if (!decoder->begin(bufferedStream.get(), &output)) {
    Serial.printf("Cannot start MP3 decoder / %s output.\r\n", kOutputName);
    return false;
  }

  lastStatsAt = millis();
  Serial.printf("Playback started: Groove Salad -> MP3 -> %s.\r\n", kOutputName);
  return true;
}
}  // namespace

void setup() {
  Serial.begin(115200);
  delay(300);
  audioLogger = &audioTerminal;
  Serial.printf("\r\nSomaPlayer ESP32-S3 %s playback POC\r\n", kOutputName);
  Serial.printf("Chip: %s, cores=%u, flash=%u bytes, PSRAM=%u bytes\r\n",
                ESP.getChipModel(), ESP.getChipCores(), ESP.getFlashChipSize(), ESP.getPsramSize());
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
    if (WiFi.status() != WL_CONNECTED || !decoder->isRunning() || output.failed() || !decoder->loop()) {
      Serial.println("Playback interrupted.");
      stopPlayback();
      scheduleRetry();
    } else if (millis() - lastStatsAt >= 10000) {
      lastStatsAt = millis();
      Serial.printf("Playing; rate=%u Hz, decoded=%u, submitted=%u, peak=%u, "
                    "heap=%u, buffer=%u, RSSI=%d dBm\r\n",
                    output.sampleRate(), output.decodedSamples(), output.submittedSamples(), output.peak(),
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
