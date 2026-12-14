#pragma once

#include <cstdint>

class AdditionalMenu {
 public:
  static constexpr int kItemCount = 3;
  static constexpr uint32_t kIdleMs = 5000;

  int selection() const { return selection_; }
  bool visible() const { return selection_ >= 0; }
  void open(uint32_t now) {
    if (!visible()) selection_ = 0;
    touch(now);
  }
  void touch(uint32_t now) { lastActivity_ = now; }
  void turn(int detent, uint32_t now) {
    selection_ = (selection_ + detent + kItemCount) % kItemCount;
    touch(now);
  }
  int secondsRemaining(uint32_t now) const {
    const uint32_t elapsed = now - lastActivity_;
    return elapsed >= kIdleMs ? 0 : (kIdleMs - elapsed + 999) / 1000;
  }
  bool idle(uint32_t now) const { return visible() && now - lastActivity_ >= kIdleMs; }
  void close() { selection_ = -1; }

 private:
  int selection_ = -1;
  uint32_t lastActivity_ = 0;
};
