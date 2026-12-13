#pragma once
#include "Runtime.h"
#include "StreamMetadataTimeline.h"

namespace player {
class StreamMetadata {
 public:
  void reset(int station = -1);
  static void receive(void *context, uint32_t offset, const char *title);
  void update(uint32_t decodedOffset, uint32_t now, uint32_t dmaDelayMs);
 private:
  StreamMetadataTimeline<SongText> timeline_;
  int station_ = -1;
  bool usable_ = true;
  uint32_t refreshedAt_ = 0;
};
}
