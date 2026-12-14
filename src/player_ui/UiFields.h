#pragma once
#include "ParallelDisplay.h"
#include "UiTextField.h"
#include "UiTypography.h"
#include "AdditionalMenu.h"
#include <algorithm>

enum class Field : unsigned {
  Status, Station, Message, Title, Artist, Stale, Footer, FooterRight, Volume,
  Counter, TuningStation, TuningTitle, TuningArtist,
  TuningStale, Description, TuningDescription, MenuTimeout, Count
};

// Fixed scratch storage, reused for one field at a time. Its packed stride is
// the current field width; taller text fields are transferred in bands.
class FieldCanvas final : public Adafruit_GFX {
 public:
  static constexpr size_t kPixels = 448 * 54;
  FieldCanvas() : Adafruit_GFX(480, 40) {}
  bool prepare(int16_t width, int16_t height, uint16_t background) {
    if (width <= 0 || height <= 0 || uint32_t(width) * height > kPixels) return false;
    _width = width; _height = height;
    std::fill_n(pixels_, uint32_t(width) * height, background);
    setTextWrap(false); setCursor(0, 0);
    return true;
  }
  void drawPixel(int16_t x, int16_t y, uint16_t color) override {
    if (x >= 0 && x < _width && y >= 0 && y < _height) pixels_[uint32_t(y) * _width + x] = color;
  }
  const uint16_t *pixels() const { return pixels_; }
 private:
  uint16_t pixels_[kPixels];
};

class UiFields {
 public:
  explicit UiFields(ParallelDisplay &screen) : screen_(screen) {}
  void invalidate() { for (auto &field : fields_) field.invalidate(); }
  void invalidate(Field id) { if (unsigned(id) < unsigned(Field::Count)) fields_[unsigned(id)].invalidate(); }
  bool text(Field id, int16_t x, int16_t y, int16_t width, int16_t height,
            const char *source, unsigned rows,
            uint16_t color, uint16_t background);
  int16_t textHeight(Field id, const char *source, int16_t width, int16_t maxHeight,
                     unsigned rows) const;
  void placeholder(int16_t x, int16_t y, int16_t size, uint16_t color, uint16_t background);
  void equalizerStatus(int x, int y, int width, bool active, uint16_t color, uint16_t background);
  void additionalMenu(int selection, int previous, int secondsRemaining);
  void equalizerMenu(const EqualizerMenuView &view, const EqualizerMenuView *previous);
  void lightingMenu(int brightness, bool full);
  void aboutMenu(const AboutMenuView &view, const AboutMenuView *previous);
  void label(int16_t x, int16_t y, const char *text, uint8_t size, uint16_t color, uint16_t background);
  void wrapped(int16_t x, int16_t y, int16_t width, const char *text, unsigned rows, uint8_t size,
               uint16_t color, uint16_t background);
 private:
  ParallelDisplay &screen_;
  FieldCanvas canvas_;
  ui::TextFieldCache fields_[unsigned(Field::Count)];
};
