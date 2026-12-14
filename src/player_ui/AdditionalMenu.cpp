#include "AdditionalMenu.h"
#include "UiFields.h"
#include <cstdio>

namespace {
constexpr int kX = 12, kY = 46, kWidth = 456, kHeight = 240;
constexpr int kTileY = 110, kTileWidth = 128, kTileHeight = 150, kTileGap = 12;
constexpr uint16_t kAmber = 0xED28, kIvory = 0xEF5D;
constexpr uint16_t kBg = 0x1082, kPanel = 0x18E3, kTile = 0x2124, kTileOutline = 0x4208;
constexpr uint16_t kSelectedTile = 0x3945, kIcon = 0xBDF6;
static_assert(kTileWidth * kTileHeight <= FieldCanvas::kPixels, "Menu tile must fit the field canvas");

void displayIcon(FieldCanvas &canvas, int x, int y, uint16_t ink, uint16_t background) {
  canvas.fillRoundRect(x - 24, y - 21, 48, 34, 5, ink);
  canvas.fillRoundRect(x - 20, y - 17, 40, 26, 2, background);
  canvas.fillRect(x - 2, y + 13, 4, 8, ink);
  canvas.fillRoundRect(x - 13, y + 20, 26, 4, 2, ink);
}

void lightingIcon(FieldCanvas &canvas, int x, int y, uint16_t ink, uint16_t background) {
  canvas.fillCircle(x, y, 13, ink);
  canvas.fillCircle(x, y, 9, background);
  for (int sign : {-1, 1}) {
    canvas.fillRect(x - 2, y + 21 * sign - 4, 4, 8, ink);
    canvas.fillRect(x + 21 * sign - 4, y - 2, 8, 4, ink);
    canvas.fillCircle(x - 16, y + 16 * sign, 2, ink);
    canvas.fillCircle(x + 16, y + 16 * sign, 2, ink);
  }
}

void aboutIcon(FieldCanvas &canvas, int x, int y, uint16_t ink, uint16_t background) {
  canvas.fillCircle(x, y, 23, ink);
  canvas.fillCircle(x, y, 19, background);
  canvas.fillCircle(x, y - 9, 3, ink);
  canvas.fillRoundRect(x - 2, y - 3, 5, 16, 2, ink);
}

struct Tile {
  const char *label;
  void (*icon)(FieldCanvas &, int, int, uint16_t, uint16_t);
};
constexpr Tile kTiles[AdditionalMenu::kItemCount] = {
    {"Display", displayIcon}, {"Lighting", lightingIcon}, {"About", aboutIcon},
};

void drawTile(ParallelDisplay &screen, FieldCanvas &canvas, int index, bool selected) {
  const int x = kX + 24 + index * (kTileWidth + kTileGap);
  const uint16_t background = selected ? kSelectedTile : kTile;
  const uint16_t border = selected ? kAmber : kTileOutline;
  canvas.prepare(kTileWidth, kTileHeight, kPanel);
  canvas.fillRoundRect(0, 0, kTileWidth, kTileHeight, 5, border);
  const int inset = selected ? 2 : 1;
  canvas.fillRoundRect(inset, inset, kTileWidth - 2 * inset,
                        kTileHeight - 2 * inset, 5 - inset, background);
  const auto &tile = kTiles[index];
  tile.icon(canvas, kTileWidth / 2, 55, selected ? kAmber : kIcon, background);
  const auto &font = typography::labelFont(2);
  const int labelWidth = ui::aa::width(font, tile.label, std::strlen(tile.label), kTileWidth);
  ui::aa::draw(canvas, font, tile.label, kTileWidth, font.height, kIvory, background,
               false, (kTileWidth - labelWidth) / 2, 101);
  screen.blitRgb565(x, kTileY, kTileWidth, kTileHeight, canvas.pixels());
}
}

void UiFields::additionalMenu(int selection, int previous, int secondsRemaining) {
  if (previous < 0) {
    screen_.fillRect(kX, kY, kWidth, kHeight, kPanel);
    screen_.drawRect(kX, kY, kWidth, kHeight, kAmber);
    label(kX + 24, kY + 14, "Menu", 3, kIvory, kPanel);
    text(Field::Footer, 16, 296, 448, typography::kFooterHeight,
         "TURN: select     PRESS: configure", 1, kIvory, kBg);
    for (int i = 0; i < AdditionalMenu::kItemCount; ++i) drawTile(screen_, canvas_, i, i == selection);
  } else if (selection != previous) {
    drawTile(screen_, canvas_, previous, false);
    drawTile(screen_, canvas_, selection, true);
  }

  char timeout[32];
  std::snprintf(timeout, sizeof(timeout), "will close in %d sec", secondsRemaining);
  constexpr int timeoutWidth = 220;
  text(Field::MenuTimeout, kX + kWidth - 24 - timeoutWidth, kY + 22,
       timeoutWidth, typography::kHeaderHeight, timeout, 1, kIcon, kPanel);
}
