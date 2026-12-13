#pragma once

#include <AudioFileSource.h>
#include <HTTPClient.h>
#include <WiFiClient.h>
#include "IcyMetadata.h"

// Plain HTTP MP3 source. ICY blocks are stripped before bytes reach the decoder.
class HttpAudioSource final : public AudioFileSource {
 public:
  ~HttpAudioSource() override { close(); }
  bool open(const char *url) override;
  bool close() override;
  bool isOpen() override;
  uint32_t read(void *data, uint32_t length) override;
  uint32_t readNonBlock(void *data, uint32_t length) override;
  uint32_t getPos() override { return position_; }
  uint32_t getSize() override { return 0; }  // Live stream has no finite size.
  using MetadataCallback = void (*)(void *, uint32_t audioOffset, const char *title);
  void onMetadata(MetadataCallback callback, void *context) { callback_ = callback; context_ = context; }

 private:
  uint32_t readAudio(void *data, uint32_t length, bool blocking);
  WiFiClient client_;
  HTTPClient http_;
  bool opened_ = false;
  uint32_t position_ = 0;
  IcyMetadata icy_;
  MetadataCallback callback_ = nullptr;
  void *context_ = nullptr;
};
