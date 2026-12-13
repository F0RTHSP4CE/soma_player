#include "StationArtwork.h"
#include "SerialFlash.h"
#include "StationPresets.h"
#include "ArtworkCatalog.generated.h"

// One image cache; a station change reads SPI flash, volume/metadata redraws reuse it.
namespace {
SerialFlash flash;
alignas(4) uint16_t pixels[artwork::kWidth * artwork::kHeight];
uint32_t checksums[player::kStationCount];
int cached = -1;
bool ready = false;
}
extern "C" {
struct ArtworkRuntimeStatus {
  uint32_t magic, ready, count, lastStation, readFailures, lastCrc;
};
volatile ArtworkRuntimeStatus artworkRuntimeStatus = {};
}

bool beginStationArtwork() {
  static_assert(player::kStationCount == artwork::kCatalogCount, "Artwork/catalog count mismatch");
  artworkRuntimeStatus.magic = 0x53415254;
  artworkRuntimeStatus.ready = 0;
  artworkRuntimeStatus.lastStation = 0xFFFFFFFF;
  ready = false; cached = -1;
  if (!flash.begin()) return false;
  artwork::Header header;
  if (!flash.read(0, &header, sizeof(header)) ||
      !artwork::validHeader(header, player::kStationCount, artwork::kCatalogSha) ||
      !flash.read(sizeof(header), checksums, sizeof(checksums))) return false;
  ready = true;
  artworkRuntimeStatus.count = header.count;
  artworkRuntimeStatus.ready = 1;
  return true;
}

const uint16_t *stationArtwork(const char *id) {
  const int index = player::stationIndex(id);
  if (!ready || index < 0) return nullptr;
  if (cached == index) return pixels;
  cached = -1;
  if (!flash.read(artwork::kHeaderBytes + index * artwork::kImageBytes, pixels, sizeof(pixels))) {
    ++artworkRuntimeStatus.readFailures; return nullptr;
  }
  const uint32_t crc = artwork::crc32(pixels, sizeof(pixels));
  artworkRuntimeStatus.lastCrc = crc;
  if (crc != checksums[index]) { ++artworkRuntimeStatus.readFailures; return nullptr; }
  cached = index;
  artworkRuntimeStatus.lastStation = index;
  return pixels;
}
