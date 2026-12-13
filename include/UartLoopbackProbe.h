#pragma once
#include <cstdint>

// Pass only after both the transmitted ping and its pong echo return in order.
class UartLoopbackProbe {
 public:
  void start(uint32_t sequence, uint32_t now) {
    sequence_ = sequence;
    startedAt_ = now;
    pending_ = true;
    sawPing_ = false;
  }
  void receivePing(uint32_t sequence) {
    if (pending_ && sequence == sequence_) sawPing_ = true;
  }
  bool receivePong(uint32_t sequence) {
    if (!pending_ || !sawPing_ || sequence != sequence_) return false;
    pending_ = false;
    return true;
  }
  bool expire(uint32_t now) {
    if (!pending_ || uint32_t(now - startedAt_) < 1000) return false;
    pending_ = false;
    return true;
  }
  bool pending() const { return pending_; }
 private:
  uint32_t sequence_ = 0, startedAt_ = 0;
  bool pending_ = false, sawPing_ = false;
};
