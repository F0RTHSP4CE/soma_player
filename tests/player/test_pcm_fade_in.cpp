#include "PcmFadeIn.h"
#include <cassert>
#include <cstdint>
#include <initializer_list>

int main() {
  PcmFadeIn fade;
  assert(fade.gain() == 65536);
  for (uint32_t rate : {8000U, 44100U, 48000U, 96000U}) {
    const uint32_t frames = rate / 2;  // 500 ms at each supported test rate.
    fade.start(frames);
    assert(fade.gain() == 0);
    uint32_t previous = 0;
    for (uint32_t i = 0; i < frames; ++i) {
      const uint32_t gain = fade.gain();
      assert(gain >= previous && gain < 65536);
      assert(fade.gain() == gain);  // Retrying a rejected frame does not advance.
      assert(PcmFadeIn::apply(32767, gain) >= 0);
      assert(PcmFadeIn::apply(-32768, gain) <= 0);
      assert(PcmFadeIn::apply(0, gain) == 0);
      if (i == frames / 2) assert(gain == 32768);
      previous = gain;
      fade.advance();
    }
    assert(fade.gain() == 65536);
    assert(PcmFadeIn::apply(32767, fade.gain()) == 32767);
    assert(PcmFadeIn::apply(-32768, fade.gain()) == -32768);
    fade.advance();
    assert(fade.gain() == 65536);
    fade.start(frames);  // A refill or station change starts again at silence.
    assert(fade.gain() == 0);
    fade.start(0);
    assert(fade.gain() == 65536);
  }
}
