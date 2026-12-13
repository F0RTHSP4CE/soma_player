#pragma once
#include <cstdint>

// Full-step quadrature decoder. Called only from the edge ISR after reset().
// Emit at a mechanical detent's electrical phase, not an arbitrary /4 boundary.
class DetentEncoder {
 public:
  void reset(uint8_t initialState, uint8_t detentState = 3) {
    // A boot sample can be between clicks. It is not the mechanical detent
    // phase. Keep that phase configured, and discard only the initial partial
    // movement until it reaches a known detent.
    previous_ = initialState & 3;
    detent_ = detentState & 3;
    movement_ = 0;
    aligned_ = previous_ == detent_;
  }

  int8_t update(uint8_t state) {
    state &= 3;
    const uint8_t changed = previous_ ^ state;
    if (!changed) return 0;
    if (changed == 3) {
      // Both bits changing means a missed/invalid transition. Do not infer its
      // direction, or join partial motion across it into an invented detent.
      previous_ = state;
      movement_ = 0;
      aligned_ = state == detent_;
      return 0;
    }
    static constexpr int8_t transitions[16] = {
      0,-1,1,0, 1,0,0,-1, -1,0,0,1, 0,1,-1,0
    };
    if (aligned_) movement_ += transitions[(previous_ << 2) | state];
    previous_ = state;
    if (state != detent_) return 0;

    // Forward/backward contact bounce cancels within the cycle. Always reset
    // at rest so partial motion cannot create a direction-dependent dead band.
    const int8_t result = aligned_ && movement_ == 4 ? 1 :
                          aligned_ && movement_ == -4 ? -1 : 0;
    movement_ = 0;
    aligned_ = true;
    return result;
  }

 private:
  uint8_t previous_ = 3, detent_ = 3;
  int8_t movement_ = 0;
  bool aligned_ = true;
};
