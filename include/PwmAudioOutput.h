#pragma once

#include <AudioOutput.h>
#include <cstddef>
#include <cstdint>

// Non-blocking bridge from ESP8266Audio samples to Espressif's timed PWM FIFO.
class PwmAudioOutput final : public AudioOutput {
 public:
  explicit PwmAudioOutput(int pin);
  bool begin() override;
  bool stop() override;
  bool SetRate(int hz) override;
  bool SetBitsPerSample(int bits) override;
  bool SetChannels(int count) override;
  bool ConsumeSample(int16_t sample[2]) override;
  bool loop() override;

  bool failed() const { return failed_; }
  uint32_t decodedSamples() const { return decodedSamples_; }
  uint32_t submittedSamples() const { return submittedSamples_; }
  uint32_t peak() const { return peak_; }
  uint32_t sampleRate() const { return hertz; }

 private:
  bool writePending();
  bool configureRate();
  bool check(int error, const char *operation);

  static constexpr size_t kChunkSamples = 128;
  int pin_;
  bool initialized_ = false;
  bool running_ = false;
  bool failed_ = false;
  int16_t pending_[kChunkSamples] = {};
  size_t pendingCount_ = 0;
  size_t pendingOffset_ = 0;
  uint32_t decodedSamples_ = 0;
  uint32_t submittedSamples_ = 0;
  uint32_t peak_ = 0;
};
