#pragma once
#include <cstddef>
#include <cstdint>

// One audio task owns the queue. Delay a decoded-frame marker by the I2S DMA
// queue duration; never publish prefetched metadata directly from the socket.
template <typename Song, size_t Capacity = 32>
class StreamMetadataTimeline {
 public:
  bool push(uint32_t offset, const Song &song) {
    if (size_ == Capacity) return false;
    events_[(head_ + size_) % Capacity] = {offset, song}; ++size_; return true;
  }
  bool take(uint32_t decodedOffset, uint32_t now, uint32_t dmaDelayMs, Song &song) {
    while (size_ && int32_t(decodedOffset - events_[head_].offset) >= 0) {
      pending_ = events_[head_].song; head_ = (head_ + 1) % Capacity; --size_;
      pendingValid_ = true; readyAt_ = now + dmaDelayMs;
    }
    if (!pendingValid_ || int32_t(now - readyAt_) < 0) return false;
    song = pending_; pendingValid_ = false; return true;
  }
  void reset() { head_ = size_ = 0; pendingValid_ = false; }
 private:
  struct Event { uint32_t offset; Song song; };
  Event events_[Capacity] = {};
  Song pending_{};
  size_t head_ = 0, size_ = 0;
  uint32_t readyAt_ = 0;
  bool pendingValid_ = false;
};
