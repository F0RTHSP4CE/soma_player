#pragma once

#include <Adafruit_GFX.h>
#include <Arduino.h>

// BTT TFT35 E3 16-bit 8080 bus. FSMC is the default; GPIO remains a benchmark/fallback.
class ParallelDisplay final : public Adafruit_GFX {
 public:
  enum class Backend { Gpio, Fsmc };
#ifdef SOMAPLAYER_DISPLAY_GPIO
  static constexpr Backend kDefaultBackend = Backend::Gpio;
#else
  static constexpr Backend kDefaultBackend = Backend::Fsmc;
#endif
  ParallelDisplay() : Adafruit_GFX(480, 320) {}
  uint16_t begin(Backend backend = kDefaultBackend);
  Backend backend() const { return backend_; }
  bool ready() const { return ready_; }
  using Adafruit_GFX::write;
  size_t write(uint8_t character) override;
  void drawPixel(int16_t x, int16_t y, uint16_t color) override;
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) override;
  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color) override { fillRect(x, y, w, 1, color); }
  void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color) override { fillRect(x, y, 1, h, color); }
  void blitRgb565(int16_t x, int16_t y, int16_t w, int16_t h, const uint16_t *pixels,
                 uint8_t sampleStep = 1);
 private:
  bool configureFsmc();
  void startPixels();
  void endPixels();
  Backend backend_ = kDefaultBackend;
  bool ready_ = false;
  void dataDirection(bool output);
  void writeBus(uint16_t value);
  void command(uint8_t value);
  void data(uint16_t value);
  uint16_t readData();
  uint16_t readId(uint8_t command);
  void window(uint16_t x, uint16_t y, uint16_t ex, uint16_t ey);
};
