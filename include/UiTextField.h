#pragma once
#include <cstdint>
#include <cstring>

namespace ui {
// Cache the displayed text, after ASCII conversion, wrapping and truncation.
// Changes to invisible trailing text must not cause LCD writes.
inline void formatFieldText(char (&out)[128], const char *source, unsigned columns, unsigned rows) {
  char text[128];
  size_t used = 0;
  for (size_t i = 0; source && source[i] && used + 1 < sizeof(text); ++i) {
    const uint8_t byte = source[i];
    if (byte >= 32 && byte < 127) text[used++] = byte;
    else if (byte < 128) text[used++] = ' ';
    else if ((byte & 0xC0) != 0x80) text[used++] = '?';
  }
  text[used] = 0;
  if (columns > 63) columns = 63;
  size_t at = 0, written = 0;
  for (unsigned row = 0; columns && row < rows && at < used; ++row) {
    size_t count = used - at;
    if (count > columns) count = columns;
    if (at + count < used && row + 1 < rows) {
      size_t split = count;
      while (split && text[at + split] != ' ') --split;
      if (split) count = split;
    }
    if (written + count + (row ? 1 : 0) >= sizeof(out)) break;
    if (row) out[written++] = '\n';
    std::memcpy(out + written, text + at, count);
    if (row + 1 == rows && at + count < used && count >= 3)
      std::memcpy(out + written + count - 3, "...", 3);
    written += count;
    at += count;
    while (text[at] == ' ') ++at;
  }
  out[written] = 0;
}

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
