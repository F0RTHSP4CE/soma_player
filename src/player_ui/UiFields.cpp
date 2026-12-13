#include "UiFields.h"

extern "C" { volatile UiRenderStats uiRenderStats = {0x53554952}; }

int16_t UiFields::textHeight(Field id, const char *source, int16_t width, int16_t maxHeight,
                            unsigned columns, unsigned rows, uint8_t size) const {
#if SOMAPLAYER_UI_FONTS
  (void)columns; (void)size;
  const auto &font = typography::fieldFont(id, maxHeight);
  return ui::aa::textHeight(font, source, width, maxHeight, rows);
#else
  (void)id; (void)width;
  char formatted[128];
  ui::formatFieldText(formatted, source, columns, rows);
  const int lineHeight = 8 * size, step = lineHeight + 3;
  unsigned lines = 1;
  for (const char *c = formatted; *c; ++c) if (*c == '\n') ++lines;
  return std::min(int(maxHeight), lineHeight + int(lines - 1) * step);
#endif
}

bool UiFields::text(Field id, int16_t x, int16_t y, int16_t width, int16_t height,
                    const char *source, unsigned columns, unsigned rows, uint8_t size,
                    uint16_t color, uint16_t background) {
  if (unsigned(id) >= unsigned(Field::Count)) return false;
  char formatted[128];
#if SOMAPLAYER_UI_FONTS
  const auto &font = typography::fieldFont(id, height);
  rows = ui::aa::rowsFor(font, rows, height);
  ui::aa::format(formatted, source, font, width - 2, rows, id == Field::Footer);
  const ui::FieldStyle style{x, y, width, height, color, background, typography::fontKey(font)};
#else
  ui::formatFieldText(formatted, source, columns, rows);
  const ui::FieldStyle style{x, y, width, height, color, background, size};
#endif
  auto &cached = fields_[unsigned(id)];
  if (cached.matches(style, formatted)) { ++uiRenderStats.skippedFields; return false; }
  if (width <= 0 || height <= 0 || size_t(width) > FieldCanvas::kPixels) return false;
  const int bandHeight = int(FieldCanvas::kPixels / width);
  const bool stationRow = id == Field::Previous2 || id == Field::Previous ||
      id == Field::Candidate || id == Field::Next || id == Field::Next2;
  unsigned visibleRows = formatted[0] ? 1 : 0;
  for (const char *byte = formatted; *byte; ++byte) if (*byte == '\n') ++visibleRows;
  // Taller fields reuse the same scratch memory in opaque horizontal bands.
  for (int bandY = 0; bandY < height; bandY += bandHeight) {
    const int currentHeight = std::min(bandHeight, int(height) - bandY);
    if (!canvas_.prepare(width, currentHeight, background)) return false;
#if SOMAPLAYER_UI_FONTS
    (void)columns; (void)size;
    const bool rightAligned = id == Field::Volume || id == Field::Counter;
    const int origin = rightAligned ? std::max(1, int(width) - 1 - ui::aa::width(font, formatted, std::strlen(formatted), width - 2)) : 1;
    const int step = ui::aa::rowStep(font, rows, height);
    const int textHeight = visibleRows ? font.height + (visibleRows - 1) * step : 0;
    const int originY = stationRow ? std::max(0, (height - textHeight) / 2) : 0;
    ui::aa::draw(canvas_, font, formatted, width, step, color, background, id == Field::Footer, origin, originY - bandY);
#else
    canvas_.setTextSize(size); canvas_.setTextColor(color, background);
    const int textHeight = visibleRows ? 8 * size + (visibleRows - 1) * (8 * size + 3) : 0;
    const int originY = stationRow ? std::max(0, (height - textHeight) / 2) : 0;
    canvas_.setCursor(0, originY - bandY);
    unsigned row = 0;
    unsigned instructionBytes = 0;
    for (const char *byte = formatted; *byte; ++byte) {
      if (*byte == '\n') canvas_.setCursor(0, originY - bandY + ++row * (8 * size + 3));
      else {
        if (id == Field::Footer && (byte == formatted || byte[-1] == ' ')) {
          if (!std::strncmp(byte, "TURN ", 5)) instructionBytes = 4;
          else if (!std::strncmp(byte, "PRESS ", 6)) instructionBytes = 5;
        }
        canvas_.setTextColor(instructionBytes ? 0xED28 : color, background);
        canvas_.write(uint8_t(*byte));
        if (instructionBytes) --instructionBytes;
      }
    }
#endif
    // Each band contains its completed text and background before transfer.
    screen_.blitRgb565(x, y + bandY, width, currentHeight, canvas_.pixels());
  }
  cached.remember(style, formatted);
  ++uiRenderStats.fieldBlits; ++uiRenderStats.fields[unsigned(id)];
  uiRenderStats.fieldPixels += uint32_t(width) * height;
  return true;
}

void UiFields::placeholder(int16_t x, int16_t y, int16_t size, uint16_t color, uint16_t background) {
  if (!canvas_.prepare(size, size, background)) return;
#if SOMAPLAYER_UI_FONTS
  const auto &font = typography::labelFont(2);
  const int width = ui::aa::width(font, "SOMA", 4, size);
  ui::aa::draw(canvas_, font, "SOMA", size, font.height, color, background, false, (size - width) / 2, (size - font.height) / 2);
#else
  canvas_.setTextSize(2); canvas_.setTextColor(color, background);
  canvas_.setCursor((size - 48) / 2, (size - 16) / 2); canvas_.print("SOMA");
#endif
  screen_.blitRgb565(x, y, size, size, canvas_.pixels());
}

#if SOMAPLAYER_UI_FONTS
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
#endif
