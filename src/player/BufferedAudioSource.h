#pragma once
#include <AudioFileSource.h>
#include <cstddef>
#include <cstdint>

// Single-audio-task ring buffer. Reads only from queued bytes, never directly
// bypassing the reserve or blocking the decoder on a network read.
class BufferedAudioSource final : public AudioFileSource {
 public:
  BufferedAudioSource(AudioFileSource &source, uint8_t *storage, size_t capacity)
      : source_(source), storage_(storage), capacity_(capacity) {}
  uint32_t read(void *data, uint32_t length) override;
  uint32_t readNonBlock(void *data, uint32_t length) override { return read(data, length); }
  bool loop() override;
  bool isOpen() override { return size_ || source_.isOpen(); }
  bool close() override { size_ = readAt_ = position_ = 0; return source_.close(); }
  uint32_t getPos() override { return position_; }
  uint32_t getSize() override { return source_.getSize(); }
  size_t getFillLevel() const { return size_; }
 private:
  AudioFileSource &source_;
  uint8_t *storage_;
  size_t capacity_, readAt_ = 0, size_ = 0;
  uint32_t position_ = 0;
};
