#pragma once
#include <cstdint>

// Host substitute for the library's output interface, not an ESP32 driver.
class AudioOutput {
 public:
  virtual ~AudioOutput() = default;
  virtual bool begin() { return false; }
  virtual bool stop() { return false; }
  virtual bool loop() { return true; }
  virtual bool SetRate(int) { return true; }
  virtual bool SetBitsPerSample(int) { return true; }
  virtual bool SetChannels(int) { return true; }
  virtual bool ConsumeSample(int16_t[2]) { return false; }
  bool SetGain(float gain) { gain_ = gain; return true; }
 protected:
  int16_t Amplify(int16_t sample) { return static_cast<int16_t>(sample * gain_); }
  uint16_t hertz = 0;
  uint8_t channels = 0;
  uint8_t bps = 0;
 private:
  float gain_ = 1;
};
