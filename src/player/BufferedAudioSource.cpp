#include "BufferedAudioSource.h"
#include <algorithm>
#include <cstring>

bool BufferedAudioSource::loop() {
  if (!storage_ || !capacity_) return false;
  if (!source_.loop()) return false;
  // Bound work per invocation so selection changes and I2S feeding stay timely.
  size_t budget = 4096;
  while (budget && size_ < capacity_) {
    const size_t writeAt = (readAt_ + size_) % capacity_;
    const size_t count = std::min(budget, std::min(capacity_ - size_, capacity_ - writeAt));
    const uint32_t received = source_.readNonBlock(storage_ + writeAt, count);
    if (received > count) return false;
    size_ += received; budget -= received;
    if (received < count) break;
  }
  return true;
}

uint32_t BufferedAudioSource::read(void *data, uint32_t length) {
  if (!data || !storage_ || !capacity_) return 0;
  const size_t count = std::min(size_t(length), size_);
  const size_t first = std::min(count, capacity_ - readAt_);
  std::memcpy(data, storage_ + readAt_, first);
  std::memcpy(static_cast<uint8_t *>(data) + first, storage_, count - first);
  readAt_ = (readAt_ + count) % capacity_;
  size_ -= count; position_ += count;
  return count;
}
