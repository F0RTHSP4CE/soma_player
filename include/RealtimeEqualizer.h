#pragma once

#include "EqualizerSettings.h"

namespace player {
struct Biquad;

class RealtimeEqualizer {
 public:
  void reset(int sampleRate);
  void setGain(float gain);
  void request(EqualizerSettings settings) { target_ = settings; }

  bool processing() const {
    return rateIndex_ >= 0 && (transition_ || !activeSettings_.flat() || target_ != activeSettings_);
  }
  bool transitioning() const { return transition_; }

  // Stage a frame in the spare history. Its state becomes current on acceptance.
  // Returns false when the audible branch is the existing flat PCM path.
  bool stage(const int16_t input[2], const int16_t flat[2], float output[2]);
  void accept();

 private:
  struct Delay { float first, second; };
  struct Bank {
    const Biquad *bands[EqualizerSettings::kBands];
    Delay delay[2][EqualizerSettings::kBands][2];
    float ceiling;
    float gain;
    bool flat;
  };
  void configure(Bank &bank, EqualizerSettings settings);
  void setBankGain(Bank &bank);
  void run(Bank &bank, const int16_t input[2], const int16_t flat[2], float output[2]);

  Bank banks_[2] = {};
  EqualizerSettings activeSettings_, incomingSettings_, target_;
  float gain_ = 1.0f;
  float fadeScale_ = 0.0f;
  uint16_t position_ = 0, warmFrames_ = 0, transitionFrames_ = 0;
  int8_t rateIndex_ = -1;
  unsigned active_ = 0, history_ = 0;
  bool transition_ = false;
};

static_assert(sizeof(RealtimeEqualizer) <= 1024, "EQ must fit its working RAM budget");
}
