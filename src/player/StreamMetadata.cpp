#include "StreamMetadata.h"
#include "WifiConsole.h"

namespace player {
void StreamMetadata::reset(int station) {
  portENTER_CRITICAL(&stateMux);
  if (streamMetadataStation == station_) streamMetadataStation = -1;
  if (station_ >= 0) tracks[station_].fromStream = false;
  portEXIT_CRITICAL(&stateMux);
  station_ = station; usable_ = true; refreshedAt_ = 0; timeline_.reset();
}

void StreamMetadata::receive(void *context, uint32_t offset, const char *title) {
  auto &self = *static_cast<StreamMetadata *>(context);
  if (!self.usable_ || self.station_ < 0) return;
  const SongText song = parseStreamSong(title);
  if (!self.timeline_.push(offset, song)) {
    self.reset(self.station_); self.usable_ = false;
    wifiLog().println("[ICY] Metadata queue full; using JSON fallback for this connection.");
    return;
  }
  portENTER_CRITICAL(&stateMux);
  if (playback.station == self.station_ && streamMetadataStation != self.station_) {
    streamMetadataStation = self.station_;
    // JSON describes the server's current song, possibly ahead of our reserve.
    // Show loading until the first stream marker reaches playback instead.
    auto &track = tracks[self.station_];
    track.available = track.loading = track.failed = track.fromStream = false;
    ++track.revision;
  }
  portEXIT_CRITICAL(&stateMux);
}

void StreamMetadata::update(uint32_t decodedOffset, uint32_t now, uint32_t dmaDelayMs) {
  if (!usable_ || station_ < 0) return;
  SongText song;
  const bool changed = timeline_.take(decodedOffset, now, dmaDelayMs, song);
  const bool refresh = now - refreshedAt_ >= 1000;
  if (!changed && !refresh) return;
  bool published = false;
  portENTER_CRITICAL(&stateMux);
  if (playback.station == station_ && (changed || streamMetadataStation == station_)) {
    auto &track = tracks[station_];
    if (changed) {
      static_cast<SongText &>(track) = song;
      track.available = song.title[0] || song.artist[0];
      track.loading = track.failed = false; track.attempted = true;
      track.attemptedAt = now; track.fromStream = track.available;
      ++track.revision; published = true;
      // Explicitly empty titles permit JSON fallback instead of retaining the
      // preceding song forever. Zero-length ICY blocks mean "no change".
      if (!track.available) streamMetadataStation = -1;
      else streamMetadataStation = station_;
    }
    if (track.fromStream) track.fetchedAt = now;
  }
  portEXIT_CRITICAL(&stateMux);
  refreshedAt_ = now;
  if (published) wifiLog().printf("[ICY] Playing metadata: %s - %s\r\n", song.artist, song.title);
}
}
