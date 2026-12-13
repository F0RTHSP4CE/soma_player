#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>

// ICY framing is outside MP3: audio byte positions never count metadata bytes.
class IcyMetadata {
 public:
  void reset(uint32_t interval = 0) {
    interval_ = left_ = interval; remaining_ = used_ = position_ = 0;
    lengthPending_ = true; text_[0] = 0;
  }
  uint32_t audioLimit(uint32_t requested) const {
    return interval_ ? std::min(requested, left_) : requested;
  }
  void audioRead(uint32_t bytes) { position_ += bytes; if (interval_) left_ -= bytes; }
  uint32_t position() const { return position_; }
  uint32_t metadataNeeded() const {
    return !interval_ || left_ ? 0 : lengthPending_ ? 1 : remaining_;
  }
  // Caller supplies at most metadataNeeded() bytes. Arbitrary TCP splits work.
  bool metadataRead(const uint8_t *data, uint32_t bytes) {
    if (!bytes) return false;
    if (lengthPending_) {
      remaining_ = uint32_t(data[0]) * 16; used_ = 0; lengthPending_ = false;
    } else {
      std::memcpy(text_ + used_, data, bytes); used_ += bytes; remaining_ -= bytes;
    }
    if (remaining_) return false;
    text_[used_] = 0; left_ = interval_; lengthPending_ = true;
    return used_ != 0;
  }
  // Apostrophes inside titles are legal; the field ends at quote+semicolon.
  const char *title() {
    char *field = text_;
    while (field && *field) {
      if (!std::strncmp(field, "StreamTitle=", 12)) {
        char *start = field + 12;
        if (*start != '\'' && *start != '"') return nullptr;
        const char quote = *start++;
        for (char *end = start; *end; ++end) {
          if (*end == quote && end[1] == ';') { *end = 0; return start; }
        }
        return nullptr;
      }
      field = std::strchr(field, ';');
      if (field) { ++field; while (*field == ' ') ++field; }
    }
    return nullptr;
  }
 private:
  uint32_t interval_ = 0, left_ = 0, remaining_ = 0, used_ = 0, position_ = 0;
  bool lengthPending_ = true;
  char text_[255 * 16 + 1] = {};
};
