#include "FirmwareUpdate.h"
#ifdef SOMAPLAYER_DISPLAY_BOOTLOADER
// Patched in the binary after linking; excluded from the CRC as four zero bytes.
__attribute__((section(".fw_manifest"), used))
extern const fwupdate::ImageHeader displayFirmwareManifest = {
  {'S','P','U','I','A','P','P','1'}, fwupdate::kBoard, fwupdate::kAppBase, 0, 0, fwupdate::kVersion, 0
};
#endif
