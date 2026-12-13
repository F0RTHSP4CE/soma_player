#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <algorithm>

namespace fwupdate {
constexpr uint32_t kBoard = 0xF207035E, kVersion = 1;
constexpr uint32_t kAppBase = 0x08010000, kAppBytes = 192 * 1024;
constexpr uint32_t kHeaderOffset = 512, kImageCrcOffset = kHeaderOffset + 20;
constexpr uint32_t kStageBase = 0x200000, kStageData = kStageBase + 4096;
constexpr uint32_t kStageEnd = kStageData + kAppBytes;
constexpr uint32_t kPending = 0xFFFFFFFE, kInstalled = 0xFFFFFFFC;
constexpr uint32_t kEnterMagic = 0x53505542;
constexpr size_t kChunk = 128;
struct ImageHeader {
  char magic[8];
  uint32_t board, address, size, crc, version, reserved;
};
struct StageHeader {
  char magic[8];
  uint32_t size, crc, board, version, headerCrc, state;
};
static_assert(sizeof(ImageHeader) == 32 && sizeof(StageHeader) == 32, "Update format layout");
inline uint32_t crcUpdate(uint32_t crc, const void *data, size_t size) {
  const auto *bytes = static_cast<const uint8_t *>(data);
  while (size--) {
    crc ^= *bytes++;
    for (unsigned bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xEDB88320U & (0U - (crc & 1)));
  }
  return crc;
}
inline uint32_t crc(const void *data, size_t size) { return crcUpdate(UINT32_MAX, data, size) ^ UINT32_MAX; }
inline bool validSize(uint32_t size) { return size >= kHeaderOffset + sizeof(ImageHeader) && size <= kAppBytes; }
inline bool validVectors(uint32_t sp, uint32_t pc, uint32_t size) {
  return sp > 0x20000000 && sp <= 0x20020000 && !(sp & 7) && (pc & 1) &&
         (pc & ~1U) >= kAppBase + kHeaderOffset + sizeof(ImageHeader) && (pc & ~1U) < kAppBase + size;
}
template <typename Read> bool checksum(Read read, uint32_t size, uint32_t &result, bool image = false) {
  uint8_t bytes[256]; uint32_t value = UINT32_MAX;
  for (uint32_t offset = 0; offset < size;) {
    const uint32_t count = std::min(uint32_t(sizeof(bytes)), size - offset);
    if (!read(offset, bytes, count)) return false;
    if (image) for (uint32_t i = 0; i < count; ++i)
      if (offset + i >= kImageCrcOffset && offset + i < kImageCrcOffset + 4) bytes[i] = 0;
    value = crcUpdate(value, bytes, count); offset += count;
  }
  result = value ^ UINT32_MAX; return true;
}
template <typename Read> bool verifyImage(Read read, ImageHeader &header) {
  uint32_t vectors[2], value;
  return read(kHeaderOffset, &header, sizeof(header)) && !std::memcmp(header.magic, "SPUIAPP1", 8) &&
         header.board == kBoard && header.address == kAppBase && header.version == kVersion &&
         header.reserved == 0 && validSize(header.size) && read(0, vectors, sizeof(vectors)) &&
         validVectors(vectors[0], vectors[1], header.size) && checksum(read, header.size, value, true) && value == header.crc;
}
inline uint32_t stageCrc(StageHeader header) { header.headerCrc = header.state = 0; return crc(&header, sizeof(header)); }
inline bool validStage(const StageHeader &h) {
  return !std::memcmp(h.magic, "SPUSTG01", 8) && h.board == kBoard && h.version == kVersion &&
         validSize(h.size) && (h.state == kPending || h.state == kInstalled) && h.headerCrc == stageCrc(h);
}

// Backend enforces the external staging range and internal application range.
// No erase of internal flash occurs until the entire staged image is verified.
template <typename Backend> class Updater {
 public:
  explicit Updater(Backend &backend) : io_(backend) {}
  bool begin(uint32_t size, uint32_t checksum) {
    receiving_ = false;
    if (!validSize(size) || !io_.eraseExternal(kStageBase, 4096) ||
        !io_.eraseExternal(kStageData, (size + 4095) & ~4095U)) return false;
    size_ = size; expectedCrc_ = checksum; offset_ = 0; receiving_ = true; return true;
  }
  uint32_t offset() const { return offset_; }
  bool data(uint32_t offset, const uint8_t *bytes, uint32_t count) {
    if (!receiving_ || !count || count > kChunk || uint64_t(offset) + count > size_) return false;
    uint8_t check[kChunk];
    if (offset < offset_) { // Lost ACK: acknowledge an identical retransmission.
      return uint64_t(offset) + count <= offset_ && io_.readExternal(kStageData + offset, check, count) && !std::memcmp(check, bytes, count);
    }
    if (offset != offset_ || !io_.writeExternal(kStageData + offset, bytes, count) ||
        !io_.readExternal(kStageData + offset, check, count) || std::memcmp(check, bytes, count)) return false;
    offset_ += count; return true;
  }
  bool commit() {
    if (!receiving_ || offset_ != size_) return false;
    auto read = [this](uint32_t at, void *data, uint32_t n) { return io_.readExternal(kStageData + at, data, n); };
    uint32_t value; ImageHeader image;
    if (!checksum(read, size_, value) || value != expectedCrc_ || !verifyImage(read, image) || image.size != size_) return false;
    StageHeader header; std::memcpy(header.magic, "SPUSTG01", 8);
    header.size = size_; header.crc = expectedCrc_; header.board = kBoard; header.version = kVersion;
    header.state = kPending; header.headerCrc = stageCrc(header);
    // Commit the magic last; a torn staging upload cannot become installable.
    if (!io_.writeExternal(kStageBase + 8, reinterpret_cast<const uint8_t *>(&header) + 8, sizeof(header) - 8) ||
        !io_.writeExternal(kStageBase, reinterpret_cast<const uint8_t *>(&header), 8)) return false;
    StageHeader check;
    receiving_ = false;
    return io_.readExternal(kStageBase, &check, sizeof(check)) && validStage(check);
  }
  bool staged(StageHeader &stage) {
    if (!io_.readExternal(kStageBase, &stage, sizeof(stage)) || !validStage(stage)) return false;
    auto read = [this](uint32_t at, void *data, uint32_t n) { return io_.readExternal(kStageData + at, data, n); };
    ImageHeader image; uint32_t value;
    return verifyImage(read, image) && image.size == stage.size && checksum(read, stage.size, value) && value == stage.crc;
  }
  bool application(ImageHeader &image) {
    return verifyImage([this](uint32_t at, void *data, uint32_t n) { return io_.readApplication(at, data, n); }, image);
  }
  bool install() {
    StageHeader stage;
    if (!staged(stage)) return false;
    ImageHeader current; uint32_t installedCrc = 0;
    const bool matches = application(current) && current.size == stage.size &&
      checksum([this](uint32_t at, void *data, uint32_t n) { return io_.readApplication(at, data, n); }, stage.size, installedCrc) && installedCrc == stage.crc;
    if (!matches) {
      if (!io_.eraseApplication()) return false;
      uint8_t bytes[256];
      for (uint32_t at = 0; at < stage.size;) {
        const uint32_t count = std::min(uint32_t(sizeof(bytes)), stage.size - at);
        if (!io_.readExternal(kStageData + at, bytes, count) || !io_.writeApplication(at, bytes, count)) return false;
        at += count;
      }
      if (!application(current) || current.size != stage.size ||
          !checksum([this](uint32_t at, void *data, uint32_t n) { return io_.readApplication(at, data, n); }, stage.size, installedCrc) || installedCrc != stage.crc) return false;
    }
    const uint32_t installed = kInstalled;
    return io_.writeExternal(kStageBase + offsetof(StageHeader, state), reinterpret_cast<const uint8_t *>(&installed), sizeof(installed));
  }
 private:
  Backend &io_;
  uint32_t size_ = 0, expectedCrc_ = 0, offset_ = 0;
  bool receiving_ = false;
};
}
