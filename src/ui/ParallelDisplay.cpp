#include "ParallelDisplay.h"
#include <stm32f2xx_hal_sram.h>
#include <glcdfont.c>  // Same classic font as Adafruit_GFX; no appearance change.

namespace {
// PE2 is FSMC_A23. With a 16-bit bus it is CPU address bit 24.
// These command/data aliases match BIGTREETECH's reference driver.
volatile uint16_t *const kCommand = reinterpret_cast<volatile uint16_t *>(0x60FFFFFEUL);
volatile uint16_t *const kData = reinterpret_cast<volatile uint16_t *>(0x61000000UL);
constexpr uint16_t kDMask = 0xC703;  // PD0/1/8/9/10/14/15
constexpr uint16_t kEMask = 0xFF80;  // PE7..15
inline void wrHigh() { GPIOD->BSRR = GPIO_PIN_5; }
inline void wrLow() { GPIOD->BSRR = uint32_t(GPIO_PIN_5) << 16; }
inline void rdHigh() { GPIOD->BSRR = GPIO_PIN_4; }
inline void rdLow() { GPIOD->BSRR = uint32_t(GPIO_PIN_4) << 16; }
inline void csHigh() { GPIOD->BSRR = GPIO_PIN_7; }
inline void csLow() { GPIOD->BSRR = uint32_t(GPIO_PIN_7) << 16; }
inline void rsHigh() { GPIOE->BSRR = GPIO_PIN_2; }
inline void rsLow() { GPIOE->BSRR = uint32_t(GPIO_PIN_2) << 16; }
}

bool ParallelDisplay::configureFsmc() {
  __HAL_RCC_FSMC_CLK_ENABLE();
  __HAL_RCC_FSMC_FORCE_RESET();
  __HAL_RCC_FSMC_RELEASE_RESET();
  GPIO_InitTypeDef pins = {};
  pins.Mode = GPIO_MODE_AF_PP;
  pins.Pull = GPIO_NOPULL;
  pins.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  pins.Alternate = GPIO_AF12_FSMC;
  pins.Pin = kDMask | GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_7;
  HAL_GPIO_Init(GPIOD, &pins);
  pins.Pin = kEMask | GPIO_PIN_2;
  HAL_GPIO_Init(GPIOE, &pins);

  SRAM_HandleTypeDef memory = {};
  memory.Instance = FSMC_NORSRAM_DEVICE;
  memory.Extended = FSMC_NORSRAM_EXTENDED_DEVICE;
  auto &config = memory.Init;
  config.NSBank = FSMC_NORSRAM_BANK1;
  config.DataAddressMux = FSMC_DATA_ADDRESS_MUX_DISABLE;
  config.MemoryType = FSMC_MEMORY_TYPE_NOR;
  config.MemoryDataWidth = FSMC_NORSRAM_MEM_BUS_WIDTH_16;
  config.BurstAccessMode = FSMC_BURST_ACCESS_MODE_DISABLE;
  config.WaitSignalPolarity = FSMC_WAIT_SIGNAL_POLARITY_LOW;
  config.WrapMode = FSMC_WRAP_MODE_DISABLE;
  config.WaitSignalActive = FSMC_WAIT_TIMING_BEFORE_WS;
  config.WriteOperation = FSMC_WRITE_OPERATION_ENABLE;
  config.WaitSignal = FSMC_WAIT_SIGNAL_DISABLE;
  config.ExtendedMode = FSMC_EXTENDED_MODE_ENABLE;
  config.AsynchronousWait = FSMC_ASYNCHRONOUS_WAIT_DISABLE;
  config.WriteBurst = FSMC_WRITE_BURST_DISABLE;

  // Conservative asynchronous timing at 120 MHz (8.33 ns HCLK). Separate slow
  // reads for controller identification and faster writes for pixel transfers.
  FSMC_NORSRAM_TimingTypeDef read = {};
  read.AddressSetupTime = 2;
  read.DataSetupTime = 63;
  read.BusTurnAroundDuration = 1;
  read.CLKDivision = 2;
  read.DataLatency = 2;
  read.AccessMode = FSMC_ACCESS_MODE_A;
  FSMC_NORSRAM_TimingTypeDef write = read;
  write.AddressSetupTime = 1;
  write.DataSetupTime = 7;
  return HAL_SRAM_Init(&memory, &read, &write) == HAL_OK;
}

void ParallelDisplay::startPixels() {
  if (backend_ == Backend::Gpio) { csLow(); rsHigh(); }
}
void ParallelDisplay::endPixels() {
  if (backend_ == Backend::Gpio) csHigh();
  else __DSB();  // Include the final posted external-memory write in timings.
}

void ParallelDisplay::dataDirection(bool output) {
  if (backend_ == Backend::Fsmc) return;
  GPIO_InitTypeDef config = {};
  config.Mode = output ? GPIO_MODE_OUTPUT_PP : GPIO_MODE_INPUT;
  config.Pull = GPIO_NOPULL;
  config.Speed = GPIO_SPEED_FREQ_HIGH;
  config.Pin = kDMask;
  HAL_GPIO_Init(GPIOD, &config);
  config.Pin = kEMask;
  HAL_GPIO_Init(GPIOE, &config);
}

void ParallelDisplay::writeBus(uint16_t value) {
  const uint16_t d = ((value & 3) << 14) | ((value & 0xC) >> 2) | ((value & 0xE000) >> 5);
  const uint16_t e = (value & 0x1FF0) << 3;
  GPIOD->BSRR = (uint32_t(kDMask & ~d) << 16) | d;
  GPIOE->BSRR = (uint32_t(kEMask & ~e) << 16) | e;
  wrLow();
  __DSB();
  __NOP(); __NOP(); __NOP(); __NOP();
  wrHigh();
  __DSB();
}

void ParallelDisplay::command(uint8_t value) {
  if (!ready_) return;
  if (backend_ == Backend::Fsmc) { __DSB(); *kCommand = value; __DSB(); return; }
  csLow(); rsLow(); writeBus(value); rsHigh(); csHigh();
}

void ParallelDisplay::data(uint16_t value) {
  if (!ready_) return;
  if (backend_ == Backend::Fsmc) { *kData = value; return; }
  csLow(); rsHigh(); writeBus(value); csHigh();
}

uint16_t ParallelDisplay::readData() {
  if (!ready_) return 0;
  if (backend_ == Backend::Fsmc) { __DSB(); return *kData; }
  csLow(); rsHigh(); rdLow();
  delayMicroseconds(2);
  const uint16_t d = GPIOD->IDR;
  const uint16_t e = GPIOE->IDR;
  rdHigh(); csHigh();
  delayMicroseconds(1);
  return ((d >> 14) & 3) | ((d & 3) << 2) | ((d & 0x700) << 5) | ((e >> 3) & 0x1FF0);
}

uint16_t ParallelDisplay::readId(uint8_t reg) {
  command(reg);
  dataDirection(false);
  readData(); readData();
  const uint16_t high = readData() & 0xFF;
  const uint16_t low = readData() & 0xFF;
  dataDirection(true);
  return (high << 8) | low;
}

uint16_t ParallelDisplay::begin(Backend backend) {
  // Disable any previous bank before changing its GPIO alternate functions.
  if (ready_ && backend_ == Backend::Fsmc) FSMC_Bank1->BTCR[0] &= ~FSMC_BCR1_MBKEN;
  ready_ = false;
  backend_ = backend;
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOE_CLK_ENABLE();
  digitalWrite(PD12, LOW); pinMode(PD12, OUTPUT);
  if (backend_ == Backend::Fsmc) {
    ready_ = configureFsmc();
  } else {
    for (uint32_t pin : {PD4, PD5, PD7, PE2}) {
      digitalWrite(pin, HIGH); pinMode(pin, OUTPUT);
    }
    dataDirection(true);
    ready_ = true;
  }
  if (!ready_) return 0;
  delay(100);
  command(0x01);  // Panel software reset; hardware reset is shared with MCU.
  delay(150);
  uint16_t id = readId(0xD3);
  if (id != 0x9488 && id != 0x7796) {
    const uint16_t alternate = readId(0xD4);
    if (alternate == 0x5310) id = alternate;
  }
  // Initialization register values follow the BTT reference for these panels.
  command(0xC0); data(0x0C); data(0x02);
  command(0xC1); data(0x44);
  command(0xC5); data(0x00); data(0x16); data(0x80);
  command(0x36); data(id == 0x5310 ? 0x60 : 0x28);
  command(0x3A); data(0x55);  // RGB565 on the 16-bit parallel bus.
  command(0xB0); data(0x00);
  command(0xB1); data(0xB0);
  command(0xB4); data(0x02);
  command(0xB6); data(0x02); data(0x02);
  command(0xE9); data(0x00);
  command(0xF7); data(0xA9); data(0x51); data(0x2C); data(0x82);
  command(0x11); delay(120);
  command(0x29); delay(20);
  fillScreen(0x1082);
  digitalWrite(PD12, HIGH);
  return id;
}

void ParallelDisplay::window(uint16_t x, uint16_t y, uint16_t ex, uint16_t ey) {
  command(0x2A); data(x >> 8); data(x & 255); data(ex >> 8); data(ex & 255);
  command(0x2B); data(y >> 8); data(y & 255); data(ey >> 8); data(ey & 255);
  command(0x2C);
}

size_t ParallelDisplay::write(uint8_t character) {
  // The GPIO backend deliberately retains GFX's original text path as a
  // reproducible legacy baseline. Custom/transparent/clipped glyphs also use it.
  if (backend_ != Backend::Fsmc || !ready_ || gfxFont || textcolor == textbgcolor ||
      character < 32 || character > 126) return Adafruit_GFX::write(character);
  const int16_t glyphWidth = 6 * textsize_x, glyphHeight = 8 * textsize_y;
  if (wrap && cursor_x + glyphWidth > _width) {
    cursor_x = 0; cursor_y += glyphHeight;
  }
  if (cursor_x < 0 || cursor_y < 0 || cursor_x + glyphWidth > _width ||
      cursor_y + glyphHeight > _height) return Adafruit_GFX::write(character);
  window(cursor_x, cursor_y, cursor_x + glyphWidth - 1, cursor_y + glyphHeight - 1);
  for (uint8_t row = 0; row < 8; ++row) {
    for (uint8_t sy = 0; sy < textsize_y; ++sy) {
      for (uint8_t column = 0; column < 6; ++column) {
        const uint16_t color = column < 5 && (font[character * 5 + column] & (1U << row)) ?
                               textcolor : textbgcolor;
        for (uint8_t sx = 0; sx < textsize_x; ++sx) *kData = color;
      }
    }
  }
  __DSB();
  cursor_x += glyphWidth;
  return 1;
}

void ParallelDisplay::drawPixel(int16_t x, int16_t y, uint16_t color) {
  if (!ready_ || x < 0 || y < 0 || x >= width() || y >= height()) return;
  window(x, y, x, y);
  data(color);
}

void ParallelDisplay::blitRgb565(int16_t x, int16_t y, int16_t w, int16_t h,
                               const uint16_t *pixels, uint8_t sampleStep) {
  if (!ready_ || !pixels || !sampleStep || x < 0 || y < 0 || w <= 0 || h <= 0 ||
      w % sampleStep || h % sampleStep) return;
  const int16_t outputWidth = w / sampleStep, outputHeight = h / sampleStep;
  if (x + outputWidth > width() || y + outputHeight > height()) return;
  window(x, y, x + outputWidth - 1, y + outputHeight - 1);
  startPixels();
  // Pixels may come from an artwork cache or a completed offscreen text field.
  if (backend_ == Backend::Fsmc) {
    if (sampleStep == 1) {
      for (int32_t i = 0; i < int32_t(w) * h; ++i) *kData = pixels[i];
    } else {
      for (int16_t row = 0; row < outputHeight; ++row)
        for (int16_t column = 0; column < outputWidth; ++column)
          *kData = pixels[int32_t(row * sampleStep) * w + column * sampleStep];
    }
  } else if (sampleStep == 1) {
    for (int32_t i = 0; i < int32_t(w) * h; ++i) writeBus(pixels[i]);
  } else {
    for (int16_t row = 0; row < outputHeight; ++row)
      for (int16_t column = 0; column < outputWidth; ++column)
        writeBus(pixels[int32_t(row * sampleStep) * w + column * sampleStep]);
  }
  endPixels();
}

void ParallelDisplay::fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) {
  if (!ready_) return;
  if (x < 0) { w += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  if (x + w > width()) w = width() - x;
  if (y + h > height()) h = height() - y;
  if (w <= 0 || h <= 0) return;
  window(x, y, x + w - 1, y + h - 1);
  startPixels();
  if (backend_ == Backend::Fsmc) {
    for (int32_t i = 0; i < int32_t(w) * h; ++i) *kData = color;
  } else {
    for (int32_t i = 0; i < int32_t(w) * h; ++i) writeBus(color);
  }
  endPixels();
}
