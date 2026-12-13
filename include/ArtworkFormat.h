#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace artwork {
constexpr uint32_t kHeaderBytes = 4096;
constexpr uint32_t kWidth = 128, kHeight = 128;
constexpr uint32_t kImageBytes = kWidth * kHeight * 2;
constexpr uint32_t kFlashBytes = 8 * 1024 * 1024;
struct Header {
  char magic[8];
  uint32_t version, count, width, height, payloadBytes, payloadCrc;
  uint8_t catalogSha[32];
};
static_assert(sizeof(Header) == 64, "Artwork binary header layout");
inline uint32_t crc32(const void *data, size_t length) {
  const auto *bytes = static_cast<const uint8_t *>(data);
  uint32_t crc = 0xFFFFFFFF;
  while (length--) {
    crc ^= *bytes++;
    for (unsigned bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320U : 0);
  }
  return ~crc;
}
inline bool validHeader(const Header &header, uint32_t count, const uint8_t *sha) {
  return !std::memcmp(header.magic, "SOMAART1", 8) && header.version == 1 &&
         header.count == count && count <= (kHeaderBytes - sizeof(Header)) / 4 &&
         header.width == kWidth && header.height == kHeight &&
         header.payloadBytes == count * kImageBytes &&
         uint64_t(kHeaderBytes) + header.payloadBytes <= kFlashBytes &&
         !std::memcmp(header.catalogSha, sha, 32);
}
}
