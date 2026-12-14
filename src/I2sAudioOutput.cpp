#include "I2sAudioOutput.h"

#include <Arduino.h>
#include <driver/i2s.h>
#include <esp_err.h>
#ifdef SOMAPLAYER_PROFILE_EQ
#include <esp_heap_caps.h>
#include <hal/cpu_hal.h>
#endif

#include "player/WifiConsole.h"

namespace {
Print &outputLog() {
  return player::wifiLog();
}

constexpr i2s_port_t kPort = I2S_NUM_0;

int16_t quantizeEq(float sample, bool &clipped) {
  if (sample < -32768.0f) { clipped = true; return -32768; }
  if (sample > 32767.0f) { clipped = true; return 32767; }
  return static_cast<int16_t>(sample >= 0.0f ? sample + 0.5f : sample - 0.5f);
}
}

I2sAudioOutput::I2sAudioOutput(int bclk, int ws, int data)
    : bclk_(bclk), ws_(ws), data_(data) {
  hertz = 44100;
  bps = 16;
  channels = 2;
  SetGain(0.125f);
}

bool I2sAudioOutput::check(int error, const char *operation) {
  if (error == ESP_OK) return true;
  outputLog().printf("[I2S] %s failed: %s\r\n", operation, esp_err_to_name(error));
  failed_ = true;
  return false;
}

bool I2sAudioOutput::SetRate(int hz) {
  if (hz < 8000 || hz > 96000) return false;
  if (hertz == hz) return true;
  hertz = hz;
  pending_ = false;
  equalizer_.reset(hz);
  return !installed_ || check(i2s_set_sample_rates(kPort, hz), "sample rate");
}

bool I2sAudioOutput::SetBitsPerSample(int bits) {
  if (bits != 16) return false;
  bps = bits;
  return true;
}

bool I2sAudioOutput::SetChannels(int count) {
  if (count != 1 && count != 2) return false;
  channels = count;
  return true;
}

bool I2sAudioOutput::SetGain(float gain) {
  const bool accepted = AudioOutput::SetGain(gain);
  equalizer_.setGain(gainF2P6 * (1.0f / 64.0f));
  pending_ = false;
  return accepted;
}

bool I2sAudioOutput::begin() {
  if (installed_) stop();
  failed_ = false;
  submitted_ = peak_ = 0;
  starvations_ = eqClips_ = 0;
  pending_ = false;
  equalizer_.reset(hertz);
#ifdef SOMAPLAYER_PROFILE_EQ
  eqTiming_[0] = eqTiming_[1] = {};
#endif
  i2s_config_t config = {};
  config.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_TX);
  config.sample_rate = hertz;
  config.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  config.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  config.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  config.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  config.dma_buf_count = 8;
  config.dma_buf_len = 256;
  config.use_apll = false;
  config.tx_desc_auto_clear = true;
  config.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  config.bits_per_chan = I2S_BITS_PER_CHAN_16BIT;
  if (!check(i2s_driver_install(kPort, &config, 32, &events_), "install")) return false;
  installed_ = true;

  i2s_pin_config_t pins = {};
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = bclk_;
  pins.ws_io_num = ws_;
  pins.data_out_num = data_;
  pins.data_in_num = I2S_PIN_NO_CHANGE;
  if (!check(i2s_set_pin(kPort, &pins), "pins") ||
      !check(i2s_zero_dma_buffer(kPort), "clear DMA")) {
    stop();
    return false;
  }
  outputLog().printf("I2S stereo output: BCLK=GPIO%d, WS=GPIO%d, DATA=GPIO%d, "
                "%u Hz, 16-bit, no MCLK\r\n", bclk_, ws_, data_, hertz);
  return true;
}

bool I2sAudioOutput::ConsumeSample(int16_t sample[2]) {
  if (!installed_ || failed_) return false;
  if (!pending_) {
    int16_t stereo[2] = {sample[0], sample[1]};
    MakeSampleStereo16(stereo);
    const uint32_t fade = fade_.gain();
    int16_t scaled[2] = {Amplify(stereo[0]), Amplify(stereo[1])};
    pendingClip_ = false;
    pendingEq_ = equalizer_.processing();
    bool filteredOutput = false;
    if (pendingEq_) {
#ifdef SOMAPLAYER_PROFILE_EQ
      const uint32_t started = cpu_hal_get_cycle_count();
#endif
      float filtered[2];
      filteredOutput = equalizer_.stage(stereo, scaled, filtered);
      if (filteredOutput) {
        const float envelope = fade * (1.0f / 65536.0f);
        scaled[0] = quantizeEq(filtered[0] * envelope, pendingClip_);
        scaled[1] = quantizeEq(filtered[1] * envelope, pendingClip_);
      }
#ifdef SOMAPLAYER_PROFILE_EQ
      const uint32_t cycles = cpu_hal_get_cycle_count() - started;
      auto &timing = eqTiming_[equalizer_.transitioning()];
      ++timing.frames;
      timing.cycles += cycles;
      if (cycles > timing.maxCycles) timing.maxCycles = cycles;
#endif
    }
    if (!filteredOutput) {
      scaled[0] = PcmFadeIn::apply(scaled[0], fade);
      scaled[1] = PcmFadeIn::apply(scaled[1], fade);
    }

    pendingPeak_ = 0;
    for (int16_t value : stereo) {
      const uint32_t magnitude = value < 0 ? -int32_t(value) : value;
      if (magnitude > pendingPeak_) pendingPeak_ = magnitude;
    }
    // ESP32 16-bit stereo DMA words contain left in the low half, right in high.
    pendingFrame_ = uint16_t(scaled[0]) | (uint32_t(uint16_t(scaled[1])) << 16);
    pending_ = true;
  }
  const uint32_t frame = muted_ ? 0 : pendingFrame_;
  size_t written = 0;
  const esp_err_t error = i2s_write(kPort, &frame, sizeof(frame), &written, 0);
  // A full DMA queue is normal backpressure: the decoder retries this sample.
  if (error != ESP_OK && error != ESP_ERR_TIMEOUT) return check(error, "write");
  if (written != sizeof(frame)) return false;
  if (pendingEq_) equalizer_.accept();
  pending_ = false;
  if (!muted_) {
    fade_.advance();
    if (pendingClip_) ++eqClips_;
  }
  ++submitted_;
  if (pendingPeak_ > peak_) peak_ = pendingPeak_;
  return true;
}

bool I2sAudioOutput::setMuted(bool muted, uint32_t fadeInMs) {
  const bool changed = muted_ != muted;
  if (muted) fade_.start(0);
  else if (changed) fade_.start(uint32_t(uint64_t(hertz) * fadeInMs / 1000));
  if (changed) pending_ = false;
  muted_ = muted;
  // Remove already queued audible samples when entering a buffering phase.
  return !changed || !muted || !installed_ || check(i2s_zero_dma_buffer(kPort), "mute DMA");
}

bool I2sAudioOutput::loop() {
  if (!events_) return !failed_;
  i2s_event_t event;
  while (xQueueReceive(events_, &event, 0) == pdTRUE) {
    // Driver TX_Q_OVF means DMA returned buffers faster than the application
    // consumed them: evidence of producer lag, not a count of silent samples.
    if (event.type == I2S_EVENT_TX_Q_OVF) ++starvations_;
    if (event.type == I2S_EVENT_DMA_ERROR) {
      outputLog().println("[I2S] DMA error event");
      failed_ = true;
    }
  }
  return !failed_;
}

bool I2sAudioOutput::stop() {
  pending_ = false;
  if (!installed_) return true;
  loop();
  const bool cleared = check(i2s_zero_dma_buffer(kPort), "clear DMA");
  const bool removed = check(i2s_driver_uninstall(kPort), "uninstall");
  installed_ = !removed;
  if (removed) events_ = nullptr;  // Driver uninstall deletes its event queue.
  return cleared && removed;
}

#ifdef SOMAPLAYER_PROFILE_EQ
void I2sAudioOutput::logEqualizerProfile(uint32_t maxServiceGapUs) {
  constexpr auto internal = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
  const auto steady = eqTiming_[0], transition = eqTiming_[1];
  outputLog().printf(
      "[eq] cycles/frame steady=%u max=%u frames=%u transition=%u max=%u frames=%u "
      "service-gap-us=%u internal-min=%u internal-largest=%u stack-free=%u\r\n",
      steady.frames ? steady.cycles / steady.frames : 0, steady.maxCycles, steady.frames,
      transition.frames ? transition.cycles / transition.frames : 0, transition.maxCycles, transition.frames,
      maxServiceGapUs, unsigned(heap_caps_get_minimum_free_size(internal)),
      unsigned(heap_caps_get_largest_free_block(internal)), unsigned(uxTaskGetStackHighWaterMark(nullptr)));
  eqTiming_[0] = eqTiming_[1] = {};
}
#endif
