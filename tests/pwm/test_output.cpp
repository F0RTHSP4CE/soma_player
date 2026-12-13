#include "PwmAudioOutput.h"
#include <pwm_audio.h>

#include <algorithm>
#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>

namespace {
int initCount = 0;
int configuredRate = 0;
int writeError = ESP_FAIL;
size_t writeLimit = 0;
bool running = false;
std::vector<int16_t> submitted;
}

const char *esp_err_to_name(int) { return "fake error"; }
int pwm_audio_init(const pwm_audio_config_t *config) {
  assert(config->gpio_num_left == 4 && config->gpio_num_right == -1);
  ++initCount;
  return ESP_OK;
}
int pwm_audio_start() { assert(!running); running = true; return ESP_OK; }
int pwm_audio_stop() { assert(running); running = false; return ESP_OK; }
int pwm_audio_set_param(int rate, ledc_timer_bit_t bits, int channels) {
  assert(!running && bits == 16 && channels == 1);
  configuredRate = rate;
  return ESP_OK;
}
int ledc_set_duty(int, int, int duty) { assert(duty == 128); return ESP_OK; }
int ledc_update_duty(int, int) { return ESP_OK; }
int pwm_audio_write(uint8_t *bytes, size_t length, size_t *written, int timeout) {
  assert(running && timeout == 0 && length % 4 == 0);
  *written = std::min(length, writeLimit);
  assert(*written % 4 == 0);
  for (size_t i = 0; i < *written; i += 2) {
    int16_t sample;
    std::memcpy(&sample, bytes + i, sizeof(sample));
    submitted.push_back(sample);
  }
  return *written == length ? ESP_OK : writeError;
}

int main() {
  PwmAudioOutput output(4);
  output.SetGain(1.0f);
  assert(output.begin() && initCount == 1);

  // A full queue must reject the next sample without consuming or duplicating it.
  std::vector<int16_t> expected;
  for (int i = 0; i < 128; ++i) {
    int16_t sample[2] = {static_cast<int16_t>(i * 2), 0};
    assert(output.ConsumeSample(sample));
    expected.push_back(i);
  }
  int16_t next[2] = {2000, 0};
  assert(!output.ConsumeSample(next));
  assert(output.decodedSamples() == 128 && output.submittedSamples() == 0);

  // A short write followed by a retry must preserve all samples and their order.
  writeLimit = 64;
  assert(!output.ConsumeSample(next));
  writeLimit = 4096;
  assert(output.ConsumeSample(next));
  assert(submitted == expected && output.submittedSamples() == 128);
  assert(output.decodedSamples() == 129);
  for (int i = 1; i < 128; ++i) assert(output.ConsumeSample(next));
  assert(output.loop());
  assert(submitted.size() == 256);
  assert(std::all_of(submitted.begin() + 128, submitted.end(), [](int16_t s) { return s == 1000; }));

  // Reconfigure timer while stopped, then restart; do not allocate another driver.
  assert(output.SetRate(48000) && configuredRate == 48000 && running);
  assert(output.stop() && output.stop());
  assert(output.begin() && initCount == 1 && output.decodedSamples() == 0);
  int16_t minimum[2] = {-32768, -32768};
  assert(output.ConsumeSample(minimum) && output.peak() == 32768);
  assert(output.SetChannels(1));
  int16_t mono[2] = {1234, -30000};
  for (int i = 1; i < 128; ++i) assert(output.ConsumeSample(mono));
  output.loop();
  assert(submitted[256] == -32768 && submitted.back() == 1234);

  // Unexpected driver errors must become visible to the reconnect state machine.
  writeLimit = 0;
  writeError = ESP_ERR_INVALID_ARG;
  for (int i = 0; i < 128; ++i) assert(output.ConsumeSample(mono));
  assert(!output.loop() && output.failed());
  assert(output.stop());
  assert(!output.SetRate(96000));
  std::cout << "PWM adapter: backpressure, partial writes, mono mixing, rate changes, retries and error propagation passed.\n";
}
