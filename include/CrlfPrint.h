#pragma once
#include <Arduino.h>

// Normalize library/printf output too, including CRLF split across write calls.
// Callers sharing a sink across tasks serialize access around this adapter.
class CrlfPrint : public Print {
 public:
  explicit CrlfPrint(Print &sink) : sink_(sink) {}
  size_t write(uint8_t byte) override {
    if (byte == '\n' && !previousCr_) {
      if (sink_.write(uint8_t('\r')) != 1) return 0;
      previousCr_ = true;
    }
    if (sink_.write(byte) != 1) return 0;
    previousCr_ = byte == '\r';
    return 1;
  }
  size_t write(const uint8_t *data, size_t length) override {
    size_t consumed = 0;
    while (consumed < length && CrlfPrint::write(data[consumed])) ++consumed;
    return consumed;
  }
 private:
  Print &sink_;
  bool previousCr_ = false;
};
