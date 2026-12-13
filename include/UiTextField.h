#pragma once
#include <cstdint>
#include <cstring>

namespace ui {
// Cache already formatted text; invisible trailing changes need no LCD writes.
struct FieldStyle {
  int16_t x, y, width, height;
  uint16_t color, background;
  uint8_t size;
  bool operator==(const FieldStyle &other) const {
    return x == other.x && y == other.y && width == other.width && height == other.height &&
           color == other.color && background == other.background && size == other.size;
  }
};
class TextFieldCache {
 public:
  bool matches(const FieldStyle &style, const char *text) const {
    return valid_ && style_ == style && !std::strcmp(text_, text);
  }
  void remember(const FieldStyle &style, const char *text) {
    style_ = style;
    std::strncpy(text_, text, sizeof(text_) - 1); text_[sizeof(text_) - 1] = 0;
    valid_ = true;
  }
  void invalidate() { valid_ = false; }
 private:
  bool valid_ = false;
  FieldStyle style_{};
  char text_[128] = {};
};
}
