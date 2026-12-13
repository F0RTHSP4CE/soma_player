#include <Arduino.h>
#include <WiFi.h>
#include <esp32-hal-bt.h>
#include <cmath>
#include "I2sAudioOutput.h"

namespace {
constexpr uint32_t kRate = 48000;
constexpr uint32_t kPeriod = 48;  // 1 kHz.
I2sAudioOutput output(SOMAPLAYER_I2S_BCLK, SOMAPLAYER_I2S_WS, SOMAPLAYER_I2S_DATA);
int16_t wave[kPeriod];
uint32_t frame = 0;
uint32_t lastLog = 0;
bool ready = false;
enum class SignalMode { Alternating, Tone, Silence, QuietUnmuted };
SignalMode signalMode = SignalMode::Alternating;
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\r\nSomaPlayer PCM5102A I2S tone test (radios off)");
  // No network initialization, saved-credential connection, or radio traffic.
  const bool wifiOff = WiFi.mode(WIFI_OFF);
#if defined(CONFIG_BT_ENABLED) && CONFIG_BT_ENABLED
  const bool bluetoothOff = btStop();
#else
  const bool bluetoothOff = true;  // Bluetooth is excluded from this framework build.
#endif
  Serial.printf("[radio] Wi-Fi=%s, Bluetooth=%s\r\n",
                wifiOff && WiFi.getMode() == WIFI_OFF ? "OFF" : "ERROR",
                bluetoothOff && !btStarted() ? "OFF" : "ERROR");
  if (!wifiOff || WiFi.getMode() != WIFI_OFF || !bluetoothOff || btStarted()) {
    Serial.println("Radio shutdown failed; tone test halted.");
    return;
  }
  Serial.println("1 kHz on both channels: two seconds tone, one second silence.");
  Serial.println("USB commands: t = continuous tone, s = digital silence, a = alternating.");
  Serial.println("q = quiet nonzero PCM (+1 LSB), preventing zero-data auto-mute.");
  Serial.println("BCLK GPIO5 / WS GPIO6 / DIN GPIO7; DAC SCK to GND.");
  Serial.println("Check DAC power, XSMT high, FMT low. Start with amplifier volume low.");
  for (uint32_t i = 0; i < kPeriod; ++i) {
    wave[i] = static_cast<int16_t>(3000.0f * sinf(6.28318530718f * i / kPeriod));
  }
  output.SetGain(1.0f);  // Waveform itself is about 9% of full scale.
  ready = output.SetRate(kRate) && output.begin();
  if (!ready) Serial.println("Tone test could not initialize I2S.");
}

void loop() {
  output.loop();
  if (!ready || output.failed()) {
    delay(100);
    return;
  }
  while (Serial.available()) {
    const char command = Serial.read();
    if (command == 't') {
      signalMode = SignalMode::Tone;
      Serial.println("[tone] Continuous 1 kHz");
    } else if (command == 's') {
      signalMode = SignalMode::Silence;
      Serial.println("[tone] Digital silence; I2S clocks remain running");
    } else if (command == 'q') {
      signalMode = SignalMode::QuietUnmuted;
      Serial.println("[tone] Quiet unmuted: constant +1 LSB on both channels, gain=1");
    } else if (command == 'a') {
      signalMode = SignalMode::Alternating;
      Serial.println("[tone] Alternating two seconds tone / one second silence");
    }
  }
  // Bound work per iteration. A full DMA queue retries the same frame next time.
  for (unsigned i = 0; i < 256; ++i) {
    const bool tone = signalMode == SignalMode::Tone ||
                      (signalMode == SignalMode::Alternating && frame % (3 * kRate) < 2 * kRate);
    // +1 LSB is a tiny DC offset, not a tone. It prevents the DAC's zero-data
    // detector from masking analog pickup during the quiet comparison.
    const int16_t value = signalMode == SignalMode::QuietUnmuted ? 1 :
                          tone ? wave[frame % kPeriod] : 0;
    int16_t stereo[2] = {value, value};
    if (!output.ConsumeSample(stereo)) break;
    // Reset on an exact waveform/envelope boundary, avoiding wrap discontinuities.
    if (++frame == 3 * kRate) frame = 0;
  }
  if (millis() - lastLog >= 3000) {
    lastLog = millis();
    Serial.printf("[tone] submitted=%u frames, peak=%u, DMA-starvations=%u, heap=%u\r\n",
                  output.submittedSamples(), output.peak(), output.starvations(), ESP.getFreeHeap());
  }
  delay(1);
}
