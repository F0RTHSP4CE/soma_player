#include "PwmAudioOutput.h"

#include <Arduino.h>
#include <esp_idf_version.h>
#include <pwm_audio.h>

PwmAudioOutput::PwmAudioOutput(int pin) : pin_(pin) {
  hertz = 44100;
  channels = 2;
  bps = 16;
  SetGain(0.125f);
}

bool PwmAudioOutput::check(int error, const char *operation) {
  if (error == ESP_OK) return true;
  Serial.printf("PWM %s failed: %s\r\n", operation, esp_err_to_name(error));
  failed_ = true;
  return false;
}

bool PwmAudioOutput::configureRate() {
  return check(pwm_audio_set_param(hertz, static_cast<ledc_timer_bit_t>(16), 1), "parameters");
}

bool PwmAudioOutput::begin() {
  if (running_) return true;
  failed_ = false;
  pendingCount_ = pendingOffset_ = 0;
  decodedSamples_ = submittedSamples_ = peak_ = 0;
  if (!initialized_) {
    pwm_audio_config_t config = {};
    config.tg_num = TIMER_GROUP_0;
    config.timer_num = TIMER_0;
    config.gpio_num_left = pin_;
    config.gpio_num_right = -1;
    config.ledc_channel_left = LEDC_CHANNEL_0;
    config.ledc_channel_right = LEDC_CHANNEL_1;
    config.ledc_timer_sel = LEDC_TIMER_0;
    config.duty_resolution = LEDC_TIMER_8_BIT;
    config.ringbuf_len = 8192;
    if (!check(pwm_audio_init(&config), "init")) return false;
    initialized_ = true;
  }
  if (!configureRate() || !check(pwm_audio_start(), "start")) return false;
  running_ = true;
  Serial.printf("PWM mono output: GPIO%d, %u Hz sample rate, 8-bit duty\r\n", pin_, hertz);
  return true;
}

bool PwmAudioOutput::stop() {
  bool ok = true;
  if (running_) ok = check(pwm_audio_stop(), "stop");
  running_ = false;
  pendingCount_ = pendingOffset_ = 0;
  if (initialized_) {
    // Keep the driver allocated across reconnects. Hold midpoint when idle;
    // the external coupling capacitor removes the resulting DC offset.
    ok = check(ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 128), "idle duty") && ok;
    ok = check(ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0), "idle update") && ok;
  }
  return ok;
}

bool PwmAudioOutput::SetRate(int hz) {
  if (hz < 8000 || hz > 48000) {
    failed_ = true;
    return false;
  }
  if (hz == hertz) return true;
  const bool restart = running_;
  if (restart && !stop()) return false;
  hertz = hz;
  if (!initialized_) return true;
  if (!configureRate()) return false;
  if (restart) {
    if (!check(pwm_audio_start(), "restart")) return false;
    running_ = true;
  }
  Serial.printf("Decoded MP3 sample rate: %d Hz\r\n", hz);
  return true;
}

bool PwmAudioOutput::SetBitsPerSample(int bits) {
  // The MP3 decoder emits signed 16-bit samples.
  if (bits != 16) {
    failed_ = true;
    return false;
  }
  bps = bits;
  return true;
}

bool PwmAudioOutput::SetChannels(int count) {
  if (count != 1 && count != 2) {
    failed_ = true;
    return false;
  }
  channels = count;
  return true;
}

bool PwmAudioOutput::writePending() {
  const size_t totalBytes = pendingCount_ * sizeof(int16_t);
  size_t written = 0;
  auto *bytes = reinterpret_cast<uint8_t *>(pending_);
  // Driver writes must be multiples of four bytes; a full mono chunk is 256.
  // A zero timeout provides backpressure without blocking the decoder task.
  const int error = pwm_audio_write(bytes + pendingOffset_, totalBytes - pendingOffset_, &written, 0);
  pendingOffset_ += written;
  submittedSamples_ += written / sizeof(int16_t);
  if (error != ESP_OK && error != ESP_FAIL) check(error, "write");
  if (pendingOffset_ != totalBytes) return false;
  pendingCount_ = pendingOffset_ = 0;
  return true;
}

bool PwmAudioOutput::ConsumeSample(int16_t sample[2]) {
  if (!running_ || failed_) return false;
  if (pendingCount_ == kChunkSamples && !writePending()) return false;
  const int32_t mono = channels == 1 ? sample[0] :
                       (static_cast<int32_t>(sample[0]) + sample[1]) / 2;
  const uint32_t magnitude = mono < 0 ? -mono : mono;
  if (magnitude > peak_) peak_ = magnitude;
  pending_[pendingCount_++] = Amplify(static_cast<int16_t>(mono));
  ++decodedSamples_;
  return true;
}

bool PwmAudioOutput::loop() {
  if (running_ && !failed_ && pendingCount_ == kChunkSamples) writePending();
  return !failed_;
}
