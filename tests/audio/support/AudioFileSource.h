#pragma once
#include <cstdint>

// Host substitute for the ESP8266Audio source interface used by the ring buffer.
class AudioFileSource {
 public:
  virtual ~AudioFileSource() = default;
  virtual uint32_t read(void *, uint32_t) { return 0; }
  virtual uint32_t readNonBlock(void *data, uint32_t length) { return read(data, length); }
  virtual bool loop() { return true; }
  virtual bool isOpen() { return false; }
  virtual bool close() { return false; }
  virtual uint32_t getPos() { return 0; }
  virtual uint32_t getSize() { return 0; }
};
