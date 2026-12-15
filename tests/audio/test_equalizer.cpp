#include "EqualizerProtocol.h"
#include "EqualizerStorage.h"
#include "AdditionalMenu.h"
#include "RealtimeEqualizer.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
using player::EqualizerSettings;
using player::RealtimeEqualizer;
constexpr int kRates[] = {8000, 11025, 12000, 16000, 22050, 24000, 32000, 44100, 48000};

float step(RealtimeEqualizer &eq, int16_t input, bool retry = false) {
  const int16_t pcm[] = {input, 0};
  float result[2];
  if (!eq.processing()) return input;
  const bool filtered = eq.stage(pcm, pcm, result);
  if (retry) {
    float retried[2];
    assert(eq.stage(pcm, pcm, retried) == filtered);
    assert(result[0] == retried[0] && result[1] == retried[1]);
  }
  eq.accept();
  assert(result[1] == 0.0f);
  assert(std::isfinite(result[0]) && result[0] >= -32768.0f && result[0] <= 32767.0f);
  return filtered ? result[0] : input;
}

void checkPeakGain() {
  RealtimeEqualizer eq;
  for (int rate : kRates) {
    for (int bass = EqualizerSettings::kMinDb; bass <= EqualizerSettings::kMaxDb; ++bass) {
      for (int mid = EqualizerSettings::kMinDb; mid <= EqualizerSettings::kMaxDb; ++mid) {
        for (int treble = EqualizerSettings::kMinDb; treble <= EqualizerSettings::kMaxDb; ++treble) {
          EqualizerSettings settings{{int8_t(bass), int8_t(mid), int8_t(treble)}};
          if (settings.flat()) continue;
          eq.request(settings);
          eq.reset(rate);
          assert(eq.processing());
          // Sum of absolute impulse taps bounds the sample peaks of arbitrary
          // bounded PCM. The generator also bounds the unsimulated tail.
          float absoluteSum = std::abs(step(eq, 32767));
          for (int i = 1; i < 512; ++i) absoluteSum += std::abs(step(eq, 0));
          assert(absoluteSum < 32768 * 0.90f);
        }
      }
    }
  }
}

void checkBandResponses() {
  constexpr double kTau = 6.283185307179586;
  constexpr int rate = 48000;
  const int frequencies[] = {120, 1000, 3500};
  const double expectedDb[] = {6, 12, 6};
  RealtimeEqualizer eq;
  eq.setGain(0.01f);
  for (int band = 0; band < EqualizerSettings::kBands; ++band) {
    EqualizerSettings settings;
    settings.db[band] = 12;
    eq.request(settings);
    eq.reset(rate);
    double inputPower = 0, outputPower = 0;
    for (int i = 0; i < rate / 4; ++i) {
      const auto input = int16_t(20000 * std::sin(i * kTau * frequencies[band] / rate));
      const double output = step(eq, input);
      if (i > rate / 20) {
        inputPower += double(input) * input;
        outputPower += output * output;
      }
    }
    const double measuredDb = 10 * std::log10(outputPower / inputPower / 0.0001);
    assert(std::abs(measuredDb - expectedDb[band]) < 0.03);
  }
}

void checkTransitions() {
  RealtimeEqualizer eq;
  constexpr int rate = 48000;
  constexpr int warm = rate * 25 / 1000, fade = rate * 30 / 1000;
  constexpr int16_t pcm = 32767;
  eq.reset(rate);
  assert(!eq.processing());
  eq.request({{12, 0, 0}});
  for (int i = 0; i < warm; ++i) assert(step(eq, pcm, true) == pcm);
  float previous = pcm;
  for (int i = 0; i < fade; ++i) {
    const float result = step(eq, pcm, true);
    assert(std::abs(result - previous) < 40.0f);
    previous = result;
    if (i == 9) eq.request({{-12, 0, 12}});
    if (i == 11) eq.request({});
  }
  assert(!eq.transitioning() && eq.processing());
  for (int i = 0; i < warm + fade; ++i) {
    const float result = step(eq, pcm, true);
    assert(std::abs(result - previous) < 40.0f);
    previous = result;
  }
  assert(!eq.processing() && previous == pcm);

  eq.request({{12, -12, 12}});
  eq.reset(44100);
  assert(eq.processing() && !eq.transitioning());
  step(eq, -32768);
  eq.reset(32000);
  assert(step(eq, 0) == 0.0f);
}

void checkProtocol() {
  StaticJsonDocument<192> doc;
  EqualizerSettings settings{{-12, 0, 12}};
  player::writeEqualizer(doc, settings);
  EqualizerSettings decoded;
  assert(player::readEqualizer(doc["eq"], decoded) && decoded == settings);
  const char *invalid[] = {"null", "{}", "[0,0]", "[0,0,0,0]", "[0,0,13]", "[-13,0,0]",
                           "[0,1.5,0]", "[0,true,0]", "[0,\"1\",0]"};
  for (const char *payload : invalid) {
    assert(!deserializeJson(doc, payload));
    assert(!player::readEqualizer(doc.as<JsonVariantConst>(), decoded) && decoded == settings);
  }
}

void checkMenuRange() {
  for (int band = 0; band < EqualizerSettings::kBands; ++band) {
    AdditionalMenu menu;
    EqualizerSettings settings;
    menu.open(0);
    menu.openSelected(0);
    for (int i = 0; i < band; ++i) menu.turnEqualizer(1, 0, settings);
    menu.pressEqualizer(0, settings);
    for (int i = 0; i < 12; ++i) assert(menu.turnEqualizer(1, 0, settings));
    assert(settings.db[band] == 12 && !menu.turnEqualizer(1, 0, settings));
    for (int i = 0; i < 24; ++i) assert(menu.turnEqualizer(-1, 0, settings));
    assert(settings.db[band] == -12 && !menu.turnEqualizer(-1, 0, settings));
  }
}

struct EqStorage {
  std::vector<int8_t> &flash;
  bool writable = true;

  size_t getBytes(const char *key, void *output, size_t capacity) const {
    assert(!std::strcmp(key, "eq"));
    if (flash.empty() || flash.size() > capacity) return 0;
    std::memcpy(output, flash.data(), flash.size());
    return flash.size();
  }

  size_t putBytes(const char *key, const void *input, size_t size) {
    assert(!std::strcmp(key, "eq"));
    if (!writable) return 0;
    const auto *bytes = static_cast<const int8_t *>(input);
    flash.assign(bytes, bytes + size);
    return size;
  }
};

void checkPersistence() {
  std::vector<int8_t> flash;
  const EqualizerSettings settings{{-12, 3, 12}};
  {
    EqStorage storage{flash};
    assert(player::restoreEqualizer(storage).flat());
    assert(player::saveEqualizer(storage, settings));
  }
  {
    EqStorage storage{flash};
    assert(player::restoreEqualizer(storage) == settings);
    storage.writable = false;
    assert(!player::saveEqualizer(storage, {}));
    assert(player::restoreEqualizer(storage) == settings);
    storage.writable = true;
    assert(player::saveEqualizer(storage, {}));
  }
  EqStorage storage{flash};
  assert(player::restoreEqualizer(storage).flat());
  flash = {-6, 3, 6};
  assert(player::restoreEqualizer(storage) == (EqualizerSettings{{-6, 3, 6}}));
  flash = {-6, 3};
  assert(player::restoreEqualizer(storage).flat());
  flash = {-6, 3, 6, 0};
  assert(player::restoreEqualizer(storage).flat());
  flash = {-12, 13, 12};
  assert(player::restoreEqualizer(storage).flat());
}
}

int main() {
  checkPeakGain();
  checkBandResponses();
  checkTransitions();
  checkProtocol();
  checkMenuRange();
  checkPersistence();
  std::puts("EQ peak headroom, band response, stereo isolation, transition retries, UART validation and storage passed.");
}
