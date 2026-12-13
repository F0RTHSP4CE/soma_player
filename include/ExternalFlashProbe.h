#pragma once
#include <cstdint>

// Fixed RAM layout, readable through ST-Link without a spare serial cable.
// status: 0 pending, 1 valid, 2 no response, 3 inconsistent ID, 4 unknown density.
struct ExternalFlashProbeResult {
  uint32_t magic, version, status;
  uint32_t jedec[3];
  uint32_t capacityBytes, statusRegister;
};
static_assert(sizeof(ExternalFlashProbeResult) == 32, "Keep SWD probe layout stable");
extern "C" { extern volatile ExternalFlashProbeResult externalFlashProbeResult; }
void probeExternalFlash();
