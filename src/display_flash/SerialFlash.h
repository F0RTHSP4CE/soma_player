#pragma once
#include <Arduino.h>
#include <SPI.h>
#include "ArtworkFormat.h"

class SerialFlash {
 public:
  bool begin();
  uint32_t id() const { return id_; }
  bool read(uint32_t address, void *data, uint32_t length);
#if defined(SOMAPLAYER_ART_INSTALLER) || defined(SOMAPLAYER_FIRMWARE_UPDATER)
  bool erase(uint32_t address, uint32_t length);
  bool write(uint32_t address, const uint8_t *data, uint32_t length);
#endif
 private:
  void select();
  void deselect();
  void addressCommand(uint8_t command, uint32_t address);
  uint8_t status();
  bool waitReady(uint32_t timeout);
  SPIClass spi_{PB5, PB4, PB3};
  uint32_t id_ = 0;
  bool ready_ = false;
};
