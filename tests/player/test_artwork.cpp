#include "ArtworkFormat.h"
#include "ArtworkCatalog.generated.h"
#include "StationPresets.h"
#include "StationStreams.generated.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

int main(int argc, char **argv) {
  assert(argc == 2);
  std::ifstream stream(argv[1], std::ios::binary);
  assert(stream);
  std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(stream)), {});
  assert(bytes.size() >= sizeof(artwork::Header));
  artwork::Header header;
  std::memcpy(&header, bytes.data(), sizeof(header));
  assert(artwork::validHeader(header, player::kStationCount, artwork::kCatalogSha));
  assert(bytes.size() == artwork::kHeaderBytes + header.payloadBytes);
  assert(artwork::crc32(bytes.data() + artwork::kHeaderBytes, header.payloadBytes) == header.payloadCrc);
  for (int station = 0; station < player::kStationCount; ++station) {
    uint32_t expected;
    std::memcpy(&expected, bytes.data() + sizeof(header) + station * sizeof(expected), sizeof(expected));
    const uint32_t offset = artwork::kHeaderBytes + station * artwork::kImageBytes;
    assert(artwork::crc32(bytes.data() + offset, artwork::kImageBytes) == expected);
    for (const char *url : player::kStationStreams[station]) {
      assert(!std::strncmp(url, "http://", 7));
      assert(std::strstr(url, ".somafm.com/"));
      assert(std::strstr(url, "-mp3"));
    }
  }
  auto invalid = header;
  invalid.catalogSha[0] ^= 1;
  assert(!artwork::validHeader(invalid, player::kStationCount, artwork::kCatalogSha));
  invalid = header; ++invalid.count;
  assert(!artwork::validHeader(invalid, player::kStationCount, artwork::kCatalogSha));
  invalid = header; invalid.payloadBytes = UINT32_MAX;
  assert(!artwork::validHeader(invalid, player::kStationCount, artwork::kCatalogSha));
  invalid = header; invalid.width = 256;
  assert(!artwork::validHeader(invalid, player::kStationCount, artwork::kCatalogSha));
  bytes.back() ^= 1;
  assert(artwork::crc32(bytes.data() + artwork::kHeaderBytes, header.payloadBytes) != header.payloadCrc);
  std::cout << "PASS: all 51 covers, CRCs, stream mappings, mismatched/corrupt artwork rejection\n";
}
