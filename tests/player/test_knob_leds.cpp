#include "KnobLedAnimation.h"
#include "StationLedThemes.generated.h"
#include <cassert>
#include <iostream>

int main() {
  assert(knobled::packed(knobled::colorAt(0)) == knobled::packed(knobled::colorAt(60000)));
  const auto initial = knobled::colorAt(0);
  assert(initial.red == 48 && initial.green == 24 && initial.blue == 0);
  for (uint32_t time = 0; time < knobled::kCycleMs; ++time) {
    const auto color = knobled::colorAt(time);
    assert(color.red <= 48 && color.green <= 48 && color.blue <= 48);
    assert(color.red == 48 || color.green == 48 || color.blue == 48);
    const auto next = knobled::colorAt(time + 1);
    const auto close = [](unsigned a, unsigned b) { return a > b ? a - b <= 1 : b - a <= 1; };
    assert(close(color.red, next.red) && close(color.green, next.green) && close(color.blue, next.blue));
  }
  uint16_t slots[knobled::kSlots];
  knobled::encode(knobled::Rgb{0x01, 0x80, 0x55}, 24, 48, slots);
  const uint8_t expected[] = {0x80, 0x01, 0x55};  // GRB, most significant bit first.
  for (unsigned led = 0; led < 4; ++led) {
    for (unsigned channel = 0; channel < 3; ++channel) {
      for (unsigned bit = 0; bit < 8; ++bit) {
        assert(slots[led * 24 + channel * 8 + bit] == ((expected[channel] & (0x80 >> bit)) ? 48 : 24));
      }
    }
  }
  for (size_t i = knobled::kColorSlots; i < knobled::kSlots; ++i) assert(slots[i] == 0);
  knobled::State state;
  assert(knobled::modeFor(state) == knobled::Mode::Buffering);
  const auto low = knobled::compose(state, 0), high = knobled::compose(state, 1500);
  assert(low.pixels[0].red > 0 && high.pixels[0].red == 48 && high.pixels[0].green == 22);
  assert(low.pixels[0].red < high.pixels[0].red);
  for (unsigned i = 1; i < 4; ++i) assert(knobled::packed(high.pixels[i]) == knobled::packed(high.pixels[0]));
  assert(knobled::packed(knobled::compose(state, 3000).pixels[0]) == knobled::packed(low.pixels[0]));

  state.tuning = true; state.palette = {{48, 0, 0}, {0, 0, 48}};
  assert(knobled::modeFor(state) == knobled::Mode::Tuning);
  for (unsigned position = 0; position < 4; ++position) {
    const auto frame = knobled::compose(state, position * 375);
    for (unsigned i = 0; i < 4; ++i) assert(frame.pixels[i].red == (i == position ? 48 : 0));
  }
  const auto between = knobled::compose(state, 187);
  assert(between.pixels[0].red && between.pixels[1].red && !between.pixels[2].red && !between.pixels[3].red);

  state.volumeActive = true;
  assert(knobled::modeFor(state) == knobled::Mode::Volume);
  state.volume = 0;
  for (auto pixel : knobled::compose(state, 0).pixels) assert(!knobled::packed(pixel));
  state.volume = 25;
  auto meter = knobled::compose(state, 0);
  assert(meter.pixels[0].green == 48 && !knobled::packed(meter.pixels[1]));
  state.volume = 26; meter = knobled::compose(state, 0);
  assert(meter.pixels[1].green > 0 && meter.pixels[1].green < 48);
  state.volume = 100; meter = knobled::compose(state, 0);
  assert(meter.pixels[0].green == 48 && meter.pixels[1].green == 48 && meter.pixels[3].red == 48);
  state.volume = 999;
  assert(knobled::packed(knobled::compose(state, 0).pixels[3]) == knobled::packed(meter.pixels[3]));

  // Each LED has independent GRB bytes, not four copies of the first pixel.
  knobled::encode(meter, 24, 48, slots);
  for (unsigned i = 0; i < 4; ++i) {
    const uint8_t channels[] = {meter.pixels[i].green, meter.pixels[i].red, meter.pixels[i].blue};
    for (unsigned c = 0; c < 3; ++c)
      for (unsigned b = 0; b < 8; ++b) assert(slots[i * 24 + c * 8 + b] == ((channels[c] & (0x80 >> b)) ? 48 : 24));
  }
  state.volumeActive = state.tuning = state.waiting = false;
  assert(knobled::modeFor(state) == knobled::Mode::Station);
  assert(knobled::compose(state, 0).pixels[0].red == 48);
  assert(knobled::compose(state, 30000).pixels[0].blue == 48);
  assert(knobled::compose(state, 60000).pixels[0].red == 48);
  for (const auto theme : player::kStationLedThemes) {
    assert(knobled::packed(theme.primary) && knobled::packed(theme.secondary));
    for (const auto color : {theme.primary, theme.secondary})
      assert(color.red <= 48 && color.green <= 48 && color.blue <= 48);
    state.palette = theme;
    for (auto mode : {knobled::Mode::Station, knobled::Mode::Buffering, knobled::Mode::Tuning, knobled::Mode::Volume}) {
      state.volumeActive = mode == knobled::Mode::Volume;
      state.tuning = mode == knobled::Mode::Tuning;
      state.waiting = mode == knobled::Mode::Buffering;
      for (uint32_t tick = 0; tick < 60000; tick += 137)
        for (auto color : knobled::compose(state, tick).pixels)
          assert(color.red <= 48 && color.green <= 48 && color.blue <= 48);
    }
  }
  static_assert(knobled::kResetSlots * 1250 >= 280000, "Reset interval must satisfy newer WS2812 LEDs");
  std::cout << "PASS: LED priority, amber breathing, tuning chase, partial volume meter, 51 artwork palettes, independent GRB encoding, brightness/reset bounds\n";
}
