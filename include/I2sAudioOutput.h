#pragma once

#include <AudioOutput.h>
#include "PcmFadeIn.h"
#include "RealtimeEqualizer.h"
#include <cstdint>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

// Stereo PCM5102A output using the ESP32-S3 I2S DMA peripheral, without MCLK.
class I2sAudioOutput final : public AudioOutput {
 public:
  I2sAudioOutput(int bclk, int ws, int data);
  bool begin() override;
  bool stop() override;
  bool SetRate(int hz) override;
  bool SetBitsPerSample(int bits) override;
  bool SetChannels(int count) override;
  bool SetGain(float gain) override;
  bool ConsumeSample(int16_t sample[2]) override;
  bool loop() override;
  bool setMuted(bool muted, uint32_t fadeInMs = 0);
  void setEqualizer(player::EqualizerSettings settings) { equalizer_.request(settings); }
  bool muted() const { return muted_; }

  bool failed() const { return failed_; }
  uint32_t sampleRate() const { return hertz; }
  uint32_t decodedSamples() const { return submitted_; }
  uint32_t submittedSamples() const { return submitted_; }
  uint32_t peak() const { return peak_; }
  uint32_t starvations() const { return starvations_; }
  uint32_t eqClips() const { return eqClips_; }
  uint32_t dmaQueueMs() const { return hertz ? (8U * 256 * 1000 + hertz - 1) / hertz : 0; }
#ifdef SOMAPLAYER_PROFILE_EQ
  void logEqualizerProfile(uint32_t maxServiceGapUs);
#endif

 private:
  bool check(int error, const char *operation);
  int bclk_, ws_, data_;
  bool installed_ = false;
  bool failed_ = false;
  bool muted_ = false;
  uint32_t submitted_ = 0;
  uint32_t peak_ = 0;
  QueueHandle_t events_ = nullptr;
  uint32_t starvations_ = 0;
  uint32_t eqClips_ = 0;
  uint32_t pendingFrame_ = 0, pendingPeak_ = 0;
  bool pending_ = false, pendingEq_ = false, pendingClip_ = false;
  PcmFadeIn fade_;
  player::RealtimeEqualizer equalizer_;
#ifdef SOMAPLAYER_PROFILE_EQ
  struct EqTiming { uint32_t frames = 0, cycles = 0, maxCycles = 0; };
  EqTiming eqTiming_[2] = {};
#endif
};
