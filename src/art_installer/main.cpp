#include <Arduino.h>
#include "ArtworkMailbox.h"
#include "SerialFlash.h"

extern "C" { ArtworkMailbox artworkMailbox = {}; }
namespace { SerialFlash flash; bool ready = false; }
void setup() {
  for (uint32_t pin : {PA4, PB6, PE6}) { digitalWrite(pin, HIGH); pinMode(pin, OUTPUT); }
  ready = flash.begin();
  artworkMailbox.jedec = flash.id();
  artworkMailbox.version = 1;
  __DMB(); artworkMailbox.magic = 0x53414D42;
}
void loop() {
  auto *request = reinterpret_cast<volatile ArtworkMailbox *>(&artworkMailbox);
  const uint32_t command = request->command;
  if (!command) { delay(1); return; }
  request->status = 1; __DMB();
  const uint32_t address = request->address, length = request->length;
  bool ok = false;
  if (ready) {
    if (command == 4) ok = true;
    else if (command == 2) ok = flash.erase(address, length);
    else if (length && length <= sizeof(artworkMailbox.data)) {
      if (command == 1) {
        ok = flash.read(address, artworkMailbox.data, length);
        if (ok) request->crc = artwork::crc32(artworkMailbox.data, length);
      } else if (command == 3 && request->crc == artwork::crc32(artworkMailbox.data, length)) {
        ok = flash.write(address, artworkMailbox.data, length);
      }
    }
  }
  __DMB(); request->command = 0; __DMB(); request->status = ok ? 2 : 3;
}
