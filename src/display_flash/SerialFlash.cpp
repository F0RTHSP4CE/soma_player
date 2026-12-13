#include "SerialFlash.h"
#include <algorithm>
#include <cstring>
#ifdef SOMAPLAYER_FIRMWARE_UPDATER
#include "FirmwareUpdate.h"
#endif

void SerialFlash::select() {
  spi_.beginTransaction(SPISettings(15000000, MSBFIRST, SPI_MODE0));
  digitalWrite(PB6, LOW);
}
void SerialFlash::deselect() { digitalWrite(PB6, HIGH); spi_.endTransaction(); }
void SerialFlash::addressCommand(uint8_t command, uint32_t address) {
  spi_.transfer(command);
  spi_.transfer(uint8_t(address >> 16)); spi_.transfer(uint8_t(address >> 8)); spi_.transfer(uint8_t(address));
}
uint8_t SerialFlash::status() {
  select(); spi_.transfer(0x05); const uint8_t value = spi_.transfer(0xFF); deselect(); return value;
}
bool SerialFlash::waitReady(uint32_t timeout) {
  const uint32_t start = millis();
  do {
    if (!(status() & 1)) return true;
    delay(1);
  } while (millis() - start < timeout);
  return false;
}
bool SerialFlash::begin() {
  digitalWrite(PB6, HIGH); pinMode(PB6, OUTPUT); spi_.begin();
  select(); spi_.transfer(0x9F);
  id_ = 0;
  for (unsigned i = 0; i < 3; ++i) id_ = (id_ << 8) | spi_.transfer(0xFF);
  deselect();
  // Only the identified 8 MiB chip and its common Winbond equivalent.
  ready_ = (id_ == 0x684017 || id_ == 0xEF4017) && waitReady(3000);
  return ready_;
}
bool SerialFlash::read(uint32_t address, void *data, uint32_t length) {
  if (!ready_ || !data || uint64_t(address) + length > artwork::kFlashBytes) return false;
  auto *bytes = static_cast<uint8_t *>(data);
  select(); addressCommand(0x03, address);
  while (length) {
    const uint32_t count = std::min(length, uint32_t(32768));
    std::memset(bytes, 0xFF, count);
    spi_.transfer(bytes, count);
    bytes += count; length -= count;
  }
  deselect();
  return true;
}

#if defined(SOMAPLAYER_ART_INSTALLER) || defined(SOMAPLAYER_FIRMWARE_UPDATER)
bool SerialFlash::erase(uint32_t address, uint32_t length) {
#ifdef SOMAPLAYER_FIRMWARE_UPDATER
  if (address < fwupdate::kStageBase || uint64_t(address) + length > fwupdate::kStageEnd) return false;
#endif
  if (!ready_ || !length || (address & 4095) || (length & 4095) ||
      uint64_t(address) + length > artwork::kFlashBytes) return false;
  // Refuse protected chips; never silently rewrite protection/status registers.
  if (status() & 0x7C) return false;
  while (length) {
    const bool block = !(address & 65535) && length >= 65536;
    const uint32_t count = block ? 65536 : 4096;
    select(); spi_.transfer(0x06); deselect();
    if (!(status() & 2)) return false;
    select(); addressCommand(block ? 0xD8 : 0x20, address); deselect();
    if (!waitReady(5000)) return false;
    address += count; length -= count;
  }
  return true;
}
bool SerialFlash::write(uint32_t address, const uint8_t *data, uint32_t length) {
#ifdef SOMAPLAYER_FIRMWARE_UPDATER
  if (address < fwupdate::kStageBase || uint64_t(address) + length > fwupdate::kStageEnd) return false;
#endif
  if (!ready_ || !data || uint64_t(address) + length > artwork::kFlashBytes) return false;
  while (length) {
    const uint32_t count = std::min(length, 256U - (address & 255));
    select(); spi_.transfer(0x06); deselect();
    if (!(status() & 2)) return false;
    select(); addressCommand(0x02, address);
    for (uint32_t i = 0; i < count; ++i) spi_.transfer(data[i]);
    deselect();
    if (!waitReady(100)) return false;
    address += count; data += count; length -= count;
  }
  return true;
}
#endif
