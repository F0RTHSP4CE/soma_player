#pragma once
#include <cstdint>

// SWD host writes parameters/data while halted, then writes command last.
// Commands: 1 read, 2 erase, 3 program, 4 identify. Status: 0 idle, 1 busy,
// 2 complete, 3 failed. CRC covers read/program data, not erased space.
struct ArtworkMailbox {
  uint32_t magic, version, command, status, address, length, crc, jedec;
  uint8_t data[32768];
};
static_assert(sizeof(ArtworkMailbox) == 32800, "SWD mailbox layout");
