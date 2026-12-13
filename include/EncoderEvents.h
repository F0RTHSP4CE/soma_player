#pragma once
#include <atomic>
#include <cstdint>

struct EncoderEvent { uint32_t micros; int32_t detent; };

// Single ISR producer, single main-loop consumer. Keeping individual timestamps
// avoids treating a delayed redraw/batch as a faster or slower physical turn.
class EncoderEvents {
 public:
  static constexpr uint32_t kCapacity = 64;
  bool push(EncoderEvent event) {
    const uint32_t write = write_.load(std::memory_order_relaxed);
    if (write - read_.load(std::memory_order_acquire) == kCapacity) return false;
    events_[write % kCapacity] = event;
    write_.store(write + 1, std::memory_order_release);
    return true;
  }
  bool pop(EncoderEvent &event) {
    const uint32_t read = read_.load(std::memory_order_relaxed);
    if (read == write_.load(std::memory_order_acquire)) return false;
    event = events_[read % kCapacity];
    read_.store(read + 1, std::memory_order_release);
    return true;
  }
 private:
  static_assert(ATOMIC_INT_LOCK_FREE == 2, "ISR queue requires lock-free index operations");
  EncoderEvent events_[kCapacity];
  std::atomic<uint32_t> read_{0}, write_{0};
};
