#pragma once
#include <cstddef>
#include <cstdint>

namespace knobled {
constexpr unsigned kCount = 4;
constexpr unsigned kBrightness = 48;  // Gentle glow: 19% peak channel duty.
constexpr uint32_t kCycleMs = 60000;
constexpr size_t kColorSlots = kCount * 24;
constexpr size_t kResetSlots = 256;  // 320 us low at 800 kHz, including newer LEDs.
constexpr size_t kSlots = kColorSlots + kResetSlots;
struct Rgb { uint8_t red, green, blue; };
struct Palette { Rgb primary, secondary; };
struct Frame { Rgb pixels[kCount]; };
enum class Mode : uint32_t { Station, Buffering, Tuning, Volume };
struct State {
  bool volumeActive = false, tuning = false, waiting = true;
  unsigned volume = 0;
  Palette palette{{48, 24, 0}, {0, 32, 48}};
};
inline Mode modeFor(const State &state) {
  if (state.volumeActive) return Mode::Volume;
  if (state.tuning) return Mode::Tuning;
  return state.waiting ? Mode::Buffering : Mode::Station;
}
inline Rgb scale(Rgb color, unsigned amount) {
  if (amount > 255) amount = 255;
  return {uint8_t((color.red * amount + 127) / 255),
          uint8_t((color.green * amount + 127) / 255),
          uint8_t((color.blue * amount + 127) / 255)};
}
inline unsigned triangle(uint32_t phase, uint32_t period) {
  const uint32_t half = period / 2;
  const uint32_t at = phase % period;
  return (at <= half ? at : period - at) * 255 / half;
}
inline Frame compose(const State &state, uint32_t phase) {
  Frame frame{};
  const Mode mode = modeFor(state);
  if (mode == Mode::Volume) {
    const Rgb colors[] = {{0, 48, 12}, {0, 48, 12}, {48, 28, 0}, {48, 0, 0}};
    const unsigned volume = state.volume > 100 ? 100 : state.volume;
    for (unsigned i = 0; i < kCount; ++i) {
      const unsigned level = volume * 4 > i * 100 ? volume * 4 - i * 100 : 0;
      frame.pixels[i] = scale(colors[i], (level > 100 ? 100 : level) * 255 / 100);
    }
  } else if (mode == Mode::Tuning) {
    const unsigned at = (phase % 1500) * 4;
    const unsigned index = at / 1500, fraction = (at % 1500) * 255 / 1500;
    frame.pixels[index] = scale(state.palette.primary, 255 - fraction);
    frame.pixels[(index + 1) % kCount] = scale(state.palette.primary, fraction);
  } else {
    Rgb color;
    if (mode == Mode::Buffering) {
      const uint32_t t = triangle(phase, 3000);
      const unsigned eased = t * t * (765 - 2 * t) / (255 * 255);
      color = scale({48, 22, 0}, 16 + eased * 239 / 255);
    } else {
      const unsigned blend = triangle(phase, kCycleMs);
      const auto mix = [blend](unsigned a, unsigned b) {
        return uint8_t((a * (255 - blend) + b * blend + 127) / 255);
      };
      color = {mix(state.palette.primary.red, state.palette.secondary.red),
               mix(state.palette.primary.green, state.palette.secondary.green),
               mix(state.palette.primary.blue, state.palette.secondary.blue)};
    }
    for (auto &pixel : frame.pixels) pixel = color;
  }
  return frame;
}
inline Rgb colorAt(uint32_t phaseMs) {
  const unsigned hue = ((phaseMs % kCycleMs) * 1536 / kCycleMs + 128) % 1536;
  const unsigned rising = hue & 255, falling = 255 - rising;
  unsigned red = 0, green = 0, blue = 0;
  switch (hue / 256) {
    case 0: red = 255; green = rising; break;
    case 1: red = falling; green = 255; break;
    case 2: green = 255; blue = rising; break;
    case 3: green = falling; blue = 255; break;
    case 4: red = rising; blue = 255; break;
    case 5: red = 255; blue = falling; break;
  }
  return {uint8_t((red * kBrightness + 127) / 255),
          uint8_t((green * kBrightness + 127) / 255),
          uint8_t((blue * kBrightness + 127) / 255)};
}
inline uint32_t packed(Rgb color) {
  return (uint32_t(color.red) << 16) | (uint32_t(color.green) << 8) | color.blue;
}
inline void encode(const Frame &frame, uint16_t zero, uint16_t one, uint16_t *slots) {
  size_t at = 0;
  for (const auto color : frame.pixels) {
    const uint8_t channels[] = {color.green, color.red, color.blue};
    for (uint8_t byte : channels) {
      for (uint8_t mask = 0x80; mask; mask >>= 1) slots[at++] = byte & mask ? one : zero;
    }
  }
  while (at < kSlots) slots[at++] = 0;
}
inline void encode(Rgb color, uint16_t zero, uint16_t one, uint16_t *slots) {
  Frame frame;
  for (auto &pixel : frame.pixels) pixel = color;
  encode(frame, zero, one, slots);
}
}
