#include "AdditionalMenu.h"
#include "UiFields.h"
#include <cstdio>

namespace {
constexpr int kX = 12, kY = 46, kWidth = 456, kHeight = 240;
constexpr int kTileY = 110, kTileWidth = 96, kTileHeight = 150, kTileGap = 8;
constexpr int kEqRowWidth = 408, kEqRowHeight = 36, kEqRowPitch = 42;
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

void equalizerIcon(FieldCanvas &canvas, int x, int y, uint16_t ink, uint16_t background) {
  for (int slider = -1; slider <= 1; ++slider) {
    const int column = x + slider * 15;
    const int handle = y + slider * 9;
    canvas.fillRect(column - 1, y - 21, 3, 44, ink);
    canvas.fillRoundRect(column - 6, handle - 3, 13, 7, 2, ink);
    canvas.fillRect(column - 3, handle, 7, 1, background);
  }
}

struct Tile {
  const char *label;
  void (*icon)(FieldCanvas &, int, int, uint16_t, uint16_t);
};
constexpr Tile kTiles[AdditionalMenu::kItemCount] = {
    {"Display", displayIcon}, {"Lighting", lightingIcon}, {"About", aboutIcon}, {"Equalizer", equalizerIcon},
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
  const auto &font = typography::fieldFont(Field::MenuTimeout, 20);
  const int labelWidth = ui::aa::width(font, tile.label, std::strlen(tile.label), kTileWidth);
  ui::aa::draw(canvas, font, tile.label, kTileWidth, font.height, kIvory, background,
               false, (kTileWidth - labelWidth) / 2, 101);
  screen.blitRgb565(x, kTileY, kTileWidth, kTileHeight, canvas.pixels());
}

void drawFilterResponse(FieldCanvas &canvas, int band, uint16_t ink) {
  struct Point { int8_t x, y; };
  static constexpr Point responses[][9] = {
      {{0, 4}, {8, 4}, {13, 4}, {17, 5}, {20, 8}, {24, 13}, {28, 16}, {33, 17}, {42, 17}},  // Low shelf
      {{0, 17}, {9, 17}, {14, 15}, {18, 8}, {21, 4}, {24, 8}, {28, 15}, {33, 17}, {42, 17}},  // Peaking
      {{0, 17}, {9, 17}, {14, 16}, {18, 13}, {22, 8}, {25, 5}, {29, 4}, {34, 4}, {42, 4}},  // High shelf
  };
  constexpr int x = 101, y = 7;
  const auto &response = responses[band];
  for (size_t i = 1; i < sizeof(response) / sizeof(response[0]); ++i) {
    const Point a = response[i - 1], b = response[i];
    canvas.drawLine(x + a.x, y + a.y, x + b.x, y + b.y, ink);
    canvas.drawLine(x + a.x, y + a.y + 1, x + b.x, y + b.y + 1, ink);
  }
}

void drawEqualizerRow(ParallelDisplay &screen, FieldCanvas &canvas, int row, const EqualizerMenuView &view) {
  constexpr const char *names[] = {"Bass", "Mid", "Treble", "Reset to flat"};
  constexpr const char *frequencies[] = {"120 Hz", "1 kHz", "3.5 kHz"};
  const bool selected = row == view.selection;
  const bool editing = selected && view.editing;
  const uint16_t background = selected ? kSelectedTile : kTile;
  const uint16_t border = selected ? kAmber : kTileOutline;
  canvas.prepare(kEqRowWidth, kEqRowHeight, background);
  canvas.drawRect(0, 0, kEqRowWidth, kEqRowHeight, border);
  if (editing) canvas.drawRect(1, 1, kEqRowWidth - 2, kEqRowHeight - 2, border);

  const auto &font = typography::labelFont(2);
  const int y = (kEqRowHeight - font.height) / 2;
  ui::aa::draw(canvas, font, names[row], kEqRowWidth, font.height, kIvory, background, false, 14, y);
  if (row < AdditionalMenu::kResetItem) {
    drawFilterResponse(canvas, row, selected ? kAmber : kIcon);
    ui::aa::draw(canvas, font, frequencies[row], kEqRowWidth, font.height, kIcon, background, false, 175, y);
    char value[12];
    const int db = view.settings.db[row];
    std::snprintf(value, sizeof(value), db ? "%+d dB" : "%d dB", db);
    const int width = ui::aa::width(font, value, std::strlen(value), 80);
    ui::aa::draw(canvas, font, value, kEqRowWidth, font.height, editing ? kAmber : kIvory,
                 background, false, kEqRowWidth - 14 - width, y);
  }
  screen.blitRgb565(kX + 24, kY + 53 + row * kEqRowPitch, kEqRowWidth, kEqRowHeight, canvas.pixels());
}
}

void UiFields::equalizerStatus(int x, int y, int width, bool active, uint16_t color, uint16_t background) {
  constexpr int height = typography::kHeaderHeight;
  canvas_.prepare(width, height, background);
  if (active) {
    const auto &font = typography::fieldFont(Field::Status, height);
    ui::aa::draw(canvas_, font, "EQ ON", width, height, color, background);
  }
  screen_.blitRgb565(x, y, width, height, canvas_.pixels());
}

void UiFields::additionalMenu(int selection, int previous, int secondsRemaining) {
  if (previous < 0) {
    invalidate(Field::MenuTimeout);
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

void UiFields::equalizerMenu(const EqualizerMenuView &view, const EqualizerMenuView *previous) {
  const bool full = !previous || view.available != previous->available;
  if (full) {
    screen_.fillRect(kX, kY, kWidth, kHeight, kPanel);
    screen_.drawRect(kX, kY, kWidth, kHeight, kAmber);
    label(kX + 24, kY + 14, "Equalizer", 3, kIvory, kPanel);
    if (!view.available) label(kX + 24, kY + 67, "Equalizer unavailable", 2, kIcon, kPanel);
  }
  const char *hint = !view.available ? "HOLD Back" :
      view.editing ? "PRESS Done   HOLD Back   TURN Adjust" :
      view.selection == AdditionalMenu::kResetItem ? "PRESS Reset   HOLD Back   TURN Select" :
      "PRESS Edit   HOLD Back   TURN Select";
  text(Field::Footer, 16, 296, 448, typography::kFooterHeight, hint, 1, kIvory, kBg);
  if (!view.available) return;
  for (int row = 0; row <= AdditionalMenu::kResetItem; ++row) {
    if (full ||
        (row == view.selection) != (row == previous->selection) ||
        (row == view.selection && view.editing != previous->editing) ||
        (row < AdditionalMenu::kResetItem && view.settings.db[row] != previous->settings.db[row])) {
      drawEqualizerRow(screen_, canvas_, row, view);
    }
  }
}
