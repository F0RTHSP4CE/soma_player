#include "I2sAudioOutput.h"

#include <Arduino.h>
#include <driver/gpio.h>
#include <driver/i2s.h>
#include <esp_err.h>
#include <soc/gpio_struct.h>

#ifdef SOMAPLAYER_USB_WIFI
#include "player/WifiConsole.h"
#endif

namespace {
Print &outputLog() {
#ifdef SOMAPLAYER_USB_WIFI
  return player::wifiLog();
#else
  return Serial;
#endif
}

constexpr i2s_port_t kPort = I2S_NUM_0;

void logOutputPin(int pin) {
  const unsigned enabled = pin < 32 ? (GPIO.enable >> pin) & 1U :
                           (GPIO.enable1.val >> (pin - 32)) & 1U;
  gpio_drive_cap_t drive = GPIO_DRIVE_CAP_DEFAULT;
  const esp_err_t result = gpio_get_drive_capability(static_cast<gpio_num_t>(pin), &drive);
  outputLog().printf("[I2S GPIO] GPIO%d: output-enable=%u open-drain=%u matrix-signal=%u "
                "OE-source=%s drive-level=%d\r\n", pin, enabled,
                unsigned(GPIO.pin[pin].pad_driver),
                unsigned(GPIO.func_out_sel_cfg[pin].func_sel),
                GPIO.func_out_sel_cfg[pin].oen_sel ? "GPIO" : "peripheral",
                result == ESP_OK ? int(drive) : -1);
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
  hertz = hz;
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

bool I2sAudioOutput::begin() {
  if (installed_) stop();
  failed_ = false;
  submitted_ = peak_ = 0;
  starvations_ = 0;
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
  logOutputPin(bclk_);
  logOutputPin(ws_);
  logOutputPin(data_);
  return true;
}

bool I2sAudioOutput::ConsumeSample(int16_t sample[2]) {
  if (!installed_ || failed_) return false;
  int16_t stereo[2] = {sample[0], sample[1]};
  MakeSampleStereo16(stereo);
  const uint32_t gain = fade_.gain();
  const int16_t left = PcmFadeIn::apply(Amplify(stereo[0]), gain);
  const int16_t right = PcmFadeIn::apply(Amplify(stereo[1]), gain);
  // ESP32 16-bit stereo DMA words contain left in the low half, right in high.
  const uint32_t frame = muted_ ? 0 : (uint16_t(left) |
                                     (uint32_t(uint16_t(right)) << 16));
  size_t written = 0;
  const esp_err_t error = i2s_write(kPort, &frame, sizeof(frame), &written, 0);
  // A full DMA queue is normal backpressure: the decoder retries this sample.
  if (error != ESP_OK && error != ESP_ERR_TIMEOUT) return check(error, "write");
  if (written != sizeof(frame)) return false;
  if (!muted_) fade_.advance();
  ++submitted_;
  for (int16_t value : stereo) {
    const uint32_t magnitude = value < 0 ? -int32_t(value) : value;
    if (magnitude > peak_) peak_ = magnitude;
  }
  return true;
}

bool I2sAudioOutput::setMuted(bool muted, uint32_t fadeInMs) {
  const bool changed = muted_ != muted;
  if (muted) fade_.start(0);
  else if (changed) fade_.start(uint32_t(uint64_t(hertz) * fadeInMs / 1000));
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
  if (!installed_) return true;
  loop();
  const bool cleared = check(i2s_zero_dma_buffer(kPort), "clear DMA");
  const bool removed = check(i2s_driver_uninstall(kPort), "uninstall");
  installed_ = !removed;
  if (removed) events_ = nullptr;  // Driver uninstall deletes its event queue.
  return cleared && removed;
}
