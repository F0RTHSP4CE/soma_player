#include "RealtimeEqualizer.h"

namespace player {
struct Biquad { float b0, b1, b2, a1, a2; };

#include "EqTables.generated.h"

static_assert(kEqStepCount == EqualizerSettings::kMaxDb - EqualizerSettings::kMinDb + 1,
              "Regenerate EQ tables after changing the gain range");

void RealtimeEqualizer::reset(int sampleRate) {
  rateIndex_ = -1;
  for (unsigned i = 0; i < sizeof(kEqRates) / sizeof(kEqRates[0]); ++i) {
    if (kEqRates[i] == sampleRate) {
      rateIndex_ = i;
      break;
    }
  }
  const int fadeFrames = sampleRate * 30 / 1000;
  fadeScale_ = fadeFrames > 0 ? 1.0f / float(fadeFrames) : 0.0f;
  warmFrames_ = sampleRate * 25 / 1000;
  transitionFrames_ = warmFrames_ + fadeFrames;
  active_ = history_ = position_ = 0;
  transition_ = false;
  activeSettings_ = target_;
  configure(banks_[active_], activeSettings_);
}

void RealtimeEqualizer::setBankGain(Bank &bank) {
  // Preserve the usual volume at low levels, then map the rest of the knob's
  // travel to this setting's safe ceiling. The gain is independent of PCM.
  const float knee = 0.5f * bank.ceiling;
  bank.gain = gain_ <= knee ? gain_ :
      knee + (gain_ - knee) * (bank.ceiling - knee) / (1.0f - knee);
}

void RealtimeEqualizer::setGain(float gain) {
  gain_ = gain > 1.0f ? 1.0f : gain;
  setBankGain(banks_[active_]);
  if (transition_) setBankGain(banks_[active_ ^ 1U]);
}

void RealtimeEqualizer::configure(Bank &bank, EqualizerSettings settings) {
  bank = {};
  bank.flat = settings.flat() || rateIndex_ < 0;
  if (bank.flat) return;
  unsigned index = 0;
  for (int band = 0; band < EqualizerSettings::kBands; ++band) {
    const int step = settings.db[band] - EqualizerSettings::kMinDb;
    if (settings.db[band]) bank.bands[band] = &kEqCoefficients[rateIndex_][band][step];
    index = index * kEqStepCount + step;
  }
  bank.ceiling = kEqGainCeiling[index] * (1.0f / 256.0f);
  setBankGain(bank);
}

void RealtimeEqualizer::run(Bank &bank, const int16_t input[2], const int16_t flat[2], float output[2]) {
  if (bank.flat) {
    output[0] = flat[0];
    output[1] = flat[1];
    return;
  }
  float left = input[0], right = input[1];
  for (int band = 0; band < EqualizerSettings::kBands; ++band) {
    const Biquad *coeff = bank.bands[band];
    if (!coeff) continue;
    const Delay *current = bank.delay[history_][band];
    Delay *next = bank.delay[history_ ^ 1U][band];

    // Transposed direct form II, with the same coefficients and separate
    // delay state for each channel.
    const float yLeft = coeff->b0 * left + current[0].first;
    const float yRight = coeff->b0 * right + current[1].first;
    next[0] = {coeff->b1 * left - coeff->a1 * yLeft + current[0].second,
               coeff->b2 * left - coeff->a2 * yLeft};
    next[1] = {coeff->b1 * right - coeff->a1 * yRight + current[1].second,
               coeff->b2 * right - coeff->a2 * yRight};
    left = yLeft;
    right = yRight;
  }
  output[0] = left * bank.gain;
  output[1] = right * bank.gain;
}

bool RealtimeEqualizer::stage(const int16_t input[2], const int16_t flat[2], float output[2]) {
  if (!transition_ && target_ != activeSettings_) {
    incomingSettings_ = target_;
    configure(banks_[active_ ^ 1U], incomingSettings_);
    position_ = 0;
    transition_ = true;
  }
  Bank &active = banks_[active_];
  run(active, input, flat, output);
  if (!transition_) return !active.flat;

  Bank &nextBank = banks_[active_ ^ 1U];
  if (position_ + 1U == transitionFrames_) {
    run(nextBank, input, flat, output);
    return !nextBank.flat;
  }
  float incoming[2];
  run(nextBank, input, flat, incoming);
  if (position_ < warmFrames_) return !active.flat;

  const float t = (position_ + 1U - warmFrames_) * fadeScale_;
  const float weight = t * t * (3.0f - 2.0f * t);
  output[0] += weight * (incoming[0] - output[0]);
  output[1] += weight * (incoming[1] - output[1]);
  return true;
}

void RealtimeEqualizer::accept() {
  history_ ^= 1U;
  if (transition_ && ++position_ == transitionFrames_) {
    active_ ^= 1U;
    activeSettings_ = incomingSettings_;
    transition_ = false;
  }
}
}
