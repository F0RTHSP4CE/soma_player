#pragma once

#include <cstdint>

enum class ButtonEvent { None, Pressed, Tap, Hold };

class EncoderButton {
 public:
  static constexpr uint32_t kDebounceMs = 30;
  static constexpr uint32_t kHoldMs = 650;

  bool awaitingPress() const { return raw_ && !pressed_; }

  ButtonEvent update(bool raw, uint32_t now) {
    if (raw != raw_) {
      raw_ = raw;
      changedAt_ = now;
    }
    if (now - changedAt_ < kDebounceMs) return ButtonEvent::None;

    if (raw_ != pressed_) {
      pressed_ = raw_;
      if (pressed_) {
        pressedAt_ = changedAt_;
        held_ = false;
        return ButtonEvent::Pressed;
      }
      if (held_) return ButtonEvent::None;
      return changedAt_ - pressedAt_ >= kHoldMs ? ButtonEvent::Hold : ButtonEvent::Tap;
    }
    if (pressed_ && !held_ && now - pressedAt_ >= kHoldMs) {
      held_ = true;
      return ButtonEvent::Hold;
    }
    return ButtonEvent::None;
  }

 private:
  uint32_t changedAt_ = 0, pressedAt_ = 0;
  bool raw_ = false, pressed_ = false, held_ = false;
};
