#include "ExternalFlashProbe.h"
#include <Arduino.h>
#include <SPI.h>

extern "C" { volatile ExternalFlashProbeResult externalFlashProbeResult = {}; }

void probeExternalFlash() {
  // Dedicated onboard SPI3: MOSI PB5, MISO PB4, SCK PB3, CS PB6.
  // Only Read JEDEC ID (9F) and Read Status (05); no write/erase commands.
  SPIClass flash(PB5, PB4, PB3);
  digitalWrite(PB6, HIGH); pinMode(PB6, OUTPUT);
  flash.begin();
  externalFlashProbeResult.magic = 0x5350464C;
  externalFlashProbeResult.version = 1;
  externalFlashProbeResult.status = 0;
  externalFlashProbeResult.capacityBytes = 0;
  externalFlashProbeResult.statusRegister = 0;
  for (unsigned trial = 0; trial < 3; ++trial) {
    flash.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
    digitalWrite(PB6, LOW);
    flash.transfer(0x9F);
    uint32_t id = 0;
    for (unsigned byte = 0; byte < 3; ++byte) id = (id << 8) | flash.transfer(0xFF);
    digitalWrite(PB6, HIGH);
    flash.endTransaction();
    externalFlashProbeResult.jedec[trial] = id;
    delay(1);
  }
  flash.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  digitalWrite(PB6, LOW);
  flash.transfer(0x05);
  externalFlashProbeResult.statusRegister = flash.transfer(0xFF);
  digitalWrite(PB6, HIGH);
  flash.endTransaction();
  flash.end();

  const uint32_t id = externalFlashProbeResult.jedec[0];
  uint32_t status = 1;
  if (id != externalFlashProbeResult.jedec[1] || id != externalFlashProbeResult.jedec[2]) status = 3;
  else if ((id >> 16) == 0 || (id >> 16) == 0xFF) status = 2;
  else {
    const uint8_t density = id & 0xFF;
    const uint8_t type = (id >> 8) & 0xFF;
    // Standard 25-series density exponent, with three-byte-addressable capacity.
    if ((type != 0x40 && type != 0x60 && type != 0x20) || density < 16 || density > 24) status = 4;
    else externalFlashProbeResult.capacityBytes = uint32_t(1) << density;
  }
  __DSB();
  externalFlashProbeResult.status = status;
}
