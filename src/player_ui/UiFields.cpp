#include "UiFields.h"

int16_t UiFields::textHeight(Field id, const char *source, int16_t width, int16_t maxHeight,
                            unsigned rows) const {

  const auto &font = typography::fieldFont(id, maxHeight);
  return ui::aa::textHeight(font, source, width, maxHeight, rows);
}

bool UiFields::text(Field id, int16_t x, int16_t y, int16_t width, int16_t height,
                    const char *source, unsigned rows,
                    uint16_t color, uint16_t background) {
  if (unsigned(id) >= unsigned(Field::Count)) return false;
  char formatted[128];
  const auto &font = typography::fieldFont(id, height);
  const bool footer = id == Field::Footer || id == Field::FooterRight;
  rows = ui::aa::rowsFor(font, rows, height);
  ui::aa::format(formatted, source, font, width - 2, rows, footer);
  const ui::FieldStyle style{x, y, width, height, color, background, typography::fontKey(font)};
  auto &cached = fields_[unsigned(id)];
  if (cached.matches(style, formatted)) return false;
  if (width <= 0 || height <= 0 || size_t(width) > FieldCanvas::kPixels) return false;
  const int bandHeight = int(FieldCanvas::kPixels / width);
  // Taller fields reuse the same scratch memory in opaque horizontal bands.
  for (int bandY = 0; bandY < height; bandY += bandHeight) {
    const int currentHeight = std::min(bandHeight, int(height) - bandY);
    if (!canvas_.prepare(width, currentHeight, background)) return false;

    const bool rightAligned = id == Field::Volume || id == Field::Counter ||
                              id == Field::MenuTimeout || id == Field::FooterRight;
    const int origin = rightAligned ? std::max(1, int(width) - 1 - ui::aa::width(font, formatted, std::strlen(formatted), width - 2)) : 1;
    const int step = ui::aa::rowStep(font, rows, height);
    ui::aa::draw(canvas_, font, formatted, width, step, color, background, footer, origin, -bandY);
    // Each band contains its completed text and background before transfer.
    screen_.blitRgb565(x, y + bandY, width, currentHeight, canvas_.pixels());
  }
  cached.remember(style, formatted);
  return true;
}

void UiFields::placeholder(int16_t x, int16_t y, int16_t size, uint16_t color, uint16_t background) {
  if (!canvas_.prepare(size, size, background)) return;
  const auto &font = typography::labelFont(2);
  const int width = ui::aa::width(font, "SOMA", 4, size);
  ui::aa::draw(canvas_, font, "SOMA", size, font.height, color, background, false, (size - width) / 2, (size - font.height) / 2);
  screen_.blitRgb565(x, y, size, size, canvas_.pixels());
}

void UiFields::label(int16_t x, int16_t y, const char *text, uint8_t size, uint16_t color, uint16_t background) {
  const auto &font = typography::labelFont(size);
  const int available = screen_.width() - x;
  char formatted[128]; ui::aa::format(formatted, text, font, available - 2, 1);
  const int width = std::min(available, ui::aa::width(font, formatted, std::strlen(formatted), available - 2) + 2);
  if (!canvas_.prepare(width, font.height, background)) return;
  ui::aa::draw(canvas_, font, formatted, width, font.height, color, background);
  screen_.blitRgb565(x, y, width, font.height, canvas_.pixels());
}
void UiFields::wrapped(int16_t x, int16_t y, int16_t width, const char *text, unsigned rows, uint8_t size,
                       uint16_t color, uint16_t background) {
  const auto &font = typography::labelFont(size);
  const int height = rows * font.height + (rows ? rows - 1 : 0) * 3;
  if (!canvas_.prepare(width, height, background)) return;
  char formatted[128]; ui::aa::format(formatted, text, font, width - 2, rows);
  ui::aa::draw(canvas_, font, formatted, width, font.height + 3, color, background);
  screen_.blitRgb565(x, y, width, height, canvas_.pixels());
}
