#include "AntialiasedFont.h"
#include "Fonts.generated.h"
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
#include <set>

using namespace ui::aa;
struct Canvas {
  int w, h; std::vector<uint16_t> pixels;
  Canvas(int width, int height, uint16_t bg) : w(width), h(height), pixels(size_t(w) * h, bg) {}
  void drawPixel(int x, int y, uint16_t color) {
    assert(x >= 0 && x < w && y >= 0 && y < h);
    pixels[size_t(y) * w + x] = color;
  }
};
void check(const Font &font, const char *source, int w, int h, unsigned rows, bool footer = false) {
  char out[128]; rows = rowsFor(font, rows, h);
  format(out, source, font, w - 2, rows, footer);
  assert(std::strlen(out) <= 127);
  const std::string text(out);
  size_t at = 0; unsigned lines = text.empty() ? 0 : 1;
  for (;;) {
    const auto end = text.find('\n', at);
    assert(width(font, text.data() + at, (end == std::string::npos ? text.size() : end) - at, w - 2) <= w - 2);
    if (end == std::string::npos) break;
    at = end + 1; ++lines;
  }
  assert(lines <= rows);
  Canvas canvas(w, h, 0x1082);
  draw(canvas, font, out, w, rowStep(font, rows, h), 0xEF5D, 0x1082, footer);
}
int main() {
  const Font *fonts[] = {&Tiny8, &Regular20, &Regular22, &Regular24, &Regular32};
  for (const auto *font : fonts) {
    for (unsigned c = 32; c < 127; ++c) {
      const auto &g = glyph(*font, c);
      assert(g.offset + (uint32_t(g.width) * g.height + 1) / 2 <= font->bytes);
      assert(font->baseline + g.y >= 0 && font->baseline + g.y + g.height <= font->height);
      char text[] = {char(c), 0}; check(*font, text, 64, font->height, 1);
    }
    check(*font, "j|[]{}~'\"Wgj", 200, font->height, 1);
    check(*font, std::string(500, 'W').c_str(), 180, font->height * 2 + 3, 2);
    check(*font, std::string(127, 'i').c_str(), 448, font->height * 4 + 9, 4);
    check(*font, "S\xc3\xb6ma \xe2\x82\xac FM", 180, font->height, 1);
  }
  for (unsigned a = 0; a < 16; ++a) {
    assert(blend(0xFFFF, 0, a) == blend(0, 0xFFFF, 15 - a));
    assert(blend(0xEF5D, 0x1082, 0) == 0x1082 && blend(0xEF5D, 0x1082, 15) == 0xEF5D);
  }
  Canvas smooth(200, 24, 0x1082);
  draw(smooth, Regular24, "SomaPlayer", 200, 24, 0xEF5D, 0x1082);
  const std::set<uint16_t> colors(smooth.pixels.begin(), smooth.pixels.end());
  assert(colors.size() > 5); // The output includes real blended edge shades.
  char out[128]; format(out, "WWWWWWWWWWWW", Regular20, 35, 1);
  assert(std::string(out).find("...") != std::string::npos);
  assert(width(Regular20, "iii", 3, 100) < width(Regular20, "WWW", 3, 100));
  check(Regular22, "TURN Volume     PRESS Tune", 438, 22, 1, true);
  check(Regular22, "TURN Browse          PRESS Confirm", 448, 22, 1, true);
  check(Regular22, std::string("PRESS ").append(121, 'W').c_str(), 448, 22, 1, true);
  check(Regular24, "A long title with apostrophes, spaces and wide W's for wrapping", 316, 48, 2);
  check(Regular24, std::string(500, 'a').c_str(), 448, 54, 3);
  check(Regular24, "A station description with several words and more than four lines of content to truncate cleanly", 256, 73, 4);
  check(Regular22, "SomaFM station name that needs two lines", 180, 45, 2);
  assert(textHeight(Regular24, "Short title", 316, 48, 2) == 24);
  const char *longTitle = "Long title before replacement with more words";
  assert(textHeight(Regular24, longTitle, 316, 48, 2) == 48);
  // The measured height must render the same wrapping when the field shrinks
  // and expands again, including a width-boundary pair of titles.
  for (const char *title : {longTitle, "Hi", longTitle, ""}) {
    const int measured = textHeight(Regular24, title, 316, 48, 2);
    check(Regular24, title, 316, measured, 2);
  }
  std::string boundary = "W";
  while (textHeight(Regular24, boundary.c_str(), 316, 48, 2) == 24) boundary += 'W';
  assert(textHeight(Regular24, boundary.c_str(), 316, 48, 2) == 48);
  boundary.pop_back();
  assert(textHeight(Regular24, boundary.c_str(), 316, 48, 2) == 24);
  // A three-line description crosses the 54-row scratch-canvas boundary.
  // Band rendering must reproduce a full canvas, even through a glyph.
  char description[128];
  format(description, "A long station description with enough words to occupy three lines while keeping the current large font size.", Regular24, 446, 3);
  assert(std::count(description, description + std::strlen(description), '\n') == 2);
  Canvas full(448, 76, 0x1082), banded(448, 76, 0x1082);
  const int descriptionStep = rowStep(Regular24, 3, 76);
  draw(full, Regular24, description, 448, descriptionStep, 0x7616, 0x1082);
  struct Band {
    Canvas &target; int top, height;
    void drawPixel(int x, int y, uint16_t color) {
      if (x >= 0 && x < target.w && y >= 0 && y < height)
        target.drawPixel(x, top + y, color);
    }
  };
  for (int top = 0; top < 76; top += 54) {
    Band band{banded, top, std::min(54, 76 - top)};
    draw(band, Regular24, description, 448, descriptionStep, 0x7616, 0x1082, false, 1, -top);
  }
  assert(full.pixels == banded.pixels);
  std::puts("AA font bounds, grayscale blending, native metrics, wrapping, footer layout and truncation tests passed");
}
