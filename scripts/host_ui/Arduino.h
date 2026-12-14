#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

using String = std::string;
class __FlashStringHelper;
class Print {
 public:
  virtual ~Print() = default;
  virtual size_t write(uint8_t byte) = 0;
  size_t print(const char *text) {
    size_t written = 0;
    while (*text) written += write(*text++);
    return written;
  }
};

namespace host {
inline uint32_t now = 0;
inline bool buttonDown = false;
inline void (*encoderInterrupt)() = nullptr;
inline std::string serialIn, serialOut;
inline size_t serialRead = 0;
}

enum { PA2, PA3, PA4, PA8, PB6, PC6, PC7, PC8, PC9, PD13, PE6 };
enum { LOW, HIGH, INPUT_PULLUP, OUTPUT, CHANGE };
constexpr uint32_t GPIO_PIN_8 = 1U << 8, GPIO_PIN_9 = 1U << 9;
struct Gpio { uint32_t IDR; };
inline Gpio gpioA{GPIO_PIN_8}, gpioC{GPIO_PIN_9};
inline Gpio *const GPIOA = &gpioA, *const GPIOC = &gpioC;

inline uint32_t millis() { return host::now; }
inline uint32_t micros() { return host::now * 1000; }
inline void delay(uint32_t) {}
inline void pinMode(uint32_t, int) {}
inline void digitalWrite(uint32_t, int) {}
inline int digitalRead(uint32_t) { return host::buttonDown ? LOW : HIGH; }
inline uint32_t digitalPinToInterrupt(uint32_t pin) { return pin; }
inline void attachInterrupt(uint32_t, void (*callback)(), int) { host::encoderInterrupt = callback; }

class HardwareSerial {
 public:
  HardwareSerial(int, int) {}
  void begin(int) {}
  size_t available() const { return host::serialIn.size() - host::serialRead; }
  int read() { return host::serialIn[host::serialRead++]; }
  size_t write(uint8_t byte) {
    host::serialOut += char(byte);
    return 1;
  }
  size_t write(const uint8_t *bytes, size_t count) {
    host::serialOut.append(reinterpret_cast<const char *>(bytes), count);
    return count;
  }
};
