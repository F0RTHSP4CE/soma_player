#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace ui { namespace aa {
struct Glyph {
  uint32_t offset;
  uint8_t width, height, advance;
  int8_t x, y;
};
struct Font {
  const Glyph *glyphs;
  const uint8_t *alpha;
  uint32_t bytes;
  uint8_t height, baseline;
};
inline const Glyph &glyph(const Font &font, uint8_t c) {
  return font.glyphs[(c >= 32 && c <= 126 ? c : uint8_t('?')) - 32];
}
inline uint16_t blend(uint16_t fg, uint16_t bg, unsigned alpha) {
  const unsigned inverse = 15 - alpha;
  const unsigned r = (((fg >> 11) * alpha + (bg >> 11) * inverse + 7) / 15);
  const unsigned g = ((((fg >> 5) & 63) * alpha + ((bg >> 5) & 63) * inverse + 7) / 15);
  const unsigned b = (((fg & 31) * alpha + (bg & 31) * inverse + 7) / 15);
  return uint16_t((r << 11) | (g << 5) | b);
}
inline int width(const Font &font, const char *text, size_t count, int boxWidth) {
  int x = 0, ink = 0;
  for (size_t i = 0; i < count; ++i) {
    if (text[i] == '\t') { x = boxWidth / 2 + 16; ink = std::max(ink, x); continue; }
    const auto &g = glyph(font, uint8_t(text[i]));
    ink = std::max(ink, x + g.x + g.width); x += g.advance;
  }
  return std::max(x, ink);
}
inline unsigned rowsFor(const Font &font, unsigned requested, int height) {
  return std::min(requested, unsigned(std::max(0, height) / font.height));
}
inline int rowStep(const Font &font, unsigned rows, int height) {
  return rows > 1 ? std::min(int(font.height) + 3, (height - font.height) / int(rows - 1)) : font.height;
}
inline void format(char (&out)[128], const char *source, const Font &font,
                   int boxWidth, unsigned rows, bool footer = false) {
  char text[128]; size_t used = 0, sourceAt = 0;
  for (; source && source[sourceAt] && used + 1 < sizeof(text); ++sourceAt) {
    const uint8_t c = source[sourceAt];
    if (c >= 32 && c < 127) text[used++] = char(c);
    else if (c < 128) text[used++] = ' ';
    else if ((c & 0xC0) != 0x80) text[used++] = '?';
  }
  const bool sourceClipped = source && source[sourceAt];
  text[used] = 0;
  if (footer) {
    char *press = std::strstr(text, "PRESS ");
    if (!press) press = std::strstr(text, "PRESS: ");
    if (press && press != text && press[-1] == ' ') {
      size_t left = size_t(press - text);
      while (left && text[left - 1] == ' ') --left;
      std::memmove(text + left + 1, press, std::strlen(press) + 1); text[left] = '\t';
    }
  }
  size_t at = 0, written = 0; const size_t total = std::strlen(text);
  for (unsigned row = 0; row < rows && at < total && boxWidth > 0; ++row) {
    size_t count = 0, split = 0;
    while (at + count < total && width(font, text + at, count + 1, boxWidth) <= boxWidth) {
      if (text[at + count] == ' ') split = count;
      ++count;
    }
    bool clipped = at + count < total || sourceClipped;
    if (clipped && row + 1 < rows && split) count = split;
    if (!count && !(clipped && row + 1 == rows)) break;
    const size_t space = sizeof(out) - 1 - written - (row ? 1 : 0);
    const bool ellipsis = clipped && (row + 1 == rows || count >= space);
    if (ellipsis) {
      if (space < 3) break;
      count = std::min(count, space - 3);
      while (count && width(font, text + at, count, boxWidth) + width(font, "...", 3, boxWidth) > boxWidth) --count;
      if (width(font, "...", 3, boxWidth) > boxWidth) break;
    }
    if (written + count + (row ? 1 : 0) + (ellipsis ? 3 : 0) >= sizeof(out)) break;
    if (row) out[written++] = '\n';
    std::memcpy(out + written, text + at, count); written += count;
    if (ellipsis) { std::memcpy(out + written, "...", 3); written += 3; }
    at += count; while (text[at] == ' ') ++at;
    if (ellipsis) break;
  }
  out[written] = 0;
}
inline int textHeight(const Font &font, const char *source, int width, int maxHeight, unsigned rows) {
  char formatted[128];
  rows = rowsFor(font, rows, maxHeight);
  format(formatted, source, font, width - 2, rows);
  unsigned lines = 1;
  for (const char *c = formatted; *c; ++c) if (*c == '\n') ++lines;
  return std::min(maxHeight, int(font.height) + int(lines - 1) * rowStep(font, rows, maxHeight));
}
template <typename Canvas> void draw(Canvas &canvas, const Font &font, const char *text,
                                    int boxWidth, int step, uint16_t color, uint16_t background,
                                    bool footer = false, int originX = 1, int originY = 0) {
  uint16_t colors[16], instructions[16];
  for (unsigned i = 0; i < 16; ++i) { colors[i] = blend(color, background, i); instructions[i] = blend(0xED28, background, i); }
  int x = originX, y = originY; unsigned instruction = 0;
  for (const char *c = text; *c; ++c) {
    if (*c == '\n') { x = originX; y += step; continue; }
    if (*c == '\t') { x = originX + (boxWidth - 2) / 2 + 16; continue; }
    if (footer && (c == text || c[-1] == ' ' || c[-1] == '\t')) {
      if (!std::strncmp(c, "TURN:", 5)) instruction = 5;
      else if (!std::strncmp(c, "PRESS:", 6)) instruction = 6;
      else if (!std::strncmp(c, "TURN ", 5)) instruction = 4;
      else if (!std::strncmp(c, "PRESS ", 6)) instruction = 5;
      else if (!std::strncmp(c, "HOLD ", 5)) instruction = 4;
    }
    const uint16_t *palette = instruction ? instructions : colors;
    const auto &g = glyph(font, uint8_t(*c));
    for (unsigned row = 0; row < g.height; ++row) for (unsigned col = 0; col < g.width; ++col) {
      const unsigned pixel = row * g.width + col;
      const uint8_t byte = font.alpha[g.offset + pixel / 2];
      const unsigned alpha = (pixel & 1) ? byte & 15 : byte >> 4;
      const int pixelX = x + g.x + int(col);
      const int pixelY = y + font.baseline + g.y + int(row);
      // Some native glyphs overhang their advance, including at the left edge.
      if (alpha && pixelX >= 0 && pixelX < boxWidth && pixelY >= 0)
        canvas.drawPixel(pixelX, pixelY, palette[alpha]);
    }
    x += g.advance;
    if (instruction) --instruction;
  }
}
}}
