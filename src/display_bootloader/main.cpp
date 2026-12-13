#include <Arduino.h>
#include <HardwareSerial.h>
#include <cstdlib>
#include <cstring>
#include "SerialFlash.h"
#include "FirmwareUpdate.h"

using namespace fwupdate;
namespace {
HardwareSerial link(PA3, PA2);
SerialFlash nor;
bool hardwareReady = false, stay = false, receiving = false;
uint32_t lastReady = 0, bootAt = 0;
char line[384]; size_t used = 0; bool overflow = false;

void cacheReset() {
  __HAL_FLASH_DATA_CACHE_DISABLE(); __HAL_FLASH_INSTRUCTION_CACHE_DISABLE();
  __HAL_FLASH_DATA_CACHE_RESET(); __HAL_FLASH_INSTRUCTION_CACHE_RESET();
  __HAL_FLASH_DATA_CACHE_ENABLE(); __HAL_FLASH_INSTRUCTION_CACHE_ENABLE();
}
struct Backend {
  bool readExternal(uint32_t at, void *data, uint32_t n) { return hardwareReady && nor.read(at, data, n); }
  bool eraseExternal(uint32_t at, uint32_t n) { return hardwareReady && nor.erase(at, n); }
  bool writeExternal(uint32_t at, const uint8_t *data, uint32_t n) { return hardwareReady && nor.write(at, data, n); }
  bool readApplication(uint32_t at, void *data, uint32_t n) {
    if (uint64_t(at) + n > kAppBytes) return false;
    std::memcpy(data, reinterpret_cast<const void *>(kAppBase + at), n); return true;
  }
  bool eraseApplication() {
    if (!hardwareReady || HAL_FLASH_Unlock() != HAL_OK) return false;
    FLASH_EraseInitTypeDef erase{}; uint32_t failedSector = 0;
    erase.TypeErase = FLASH_TYPEERASE_SECTORS; erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;
    erase.Sector = FLASH_SECTOR_4; erase.NbSectors = 2;
    const bool ok = HAL_FLASHEx_Erase(&erase, &failedSector) == HAL_OK;
    HAL_FLASH_Lock(); cacheReset(); return ok;
  }
  bool writeApplication(uint32_t at, const uint8_t *data, uint32_t n) {
    if (!hardwareReady || (at & 3) || uint64_t(at) + ((n + 3) & ~3U) > kAppBytes || HAL_FLASH_Unlock() != HAL_OK) return false;
    bool ok = true;
    for (uint32_t i = 0; i < n; i += 4) {
      uint32_t word = UINT32_MAX; std::memcpy(&word, data + i, std::min(uint32_t(4), n - i));
      if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, kAppBase + at + i, word) != HAL_OK) { ok = false; break; }
    }
    HAL_FLASH_Lock(); cacheReset(); return ok;
  }
} backend;
Updater<Backend> updater(backend);

void ready() {
  ImageHeader image;
  link.print("SPU1 READY 1 "); link.print(kBoard, HEX); link.print(' ');
  link.println(updater.application(image) ? "APP" : "RECOVERY"); lastReady = millis();
}
[[noreturn]] void jumpApplication() {
  const uint32_t sp = *reinterpret_cast<const uint32_t *>(kAppBase);
  const uint32_t pc = *reinterpret_cast<const uint32_t *>(kAppBase + 4);
  link.flush(); link.end();
  __disable_irq(); SysTick->CTRL = 0; SysTick->LOAD = 0; SysTick->VAL = 0;
  HAL_RCC_DeInit(); HAL_DeInit();
  for (unsigned i = 0; i < 8; ++i) { NVIC->ICER[i] = UINT32_MAX; NVIC->ICPR[i] = UINT32_MAX; }
  SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk | SCB_ICSR_PENDSVCLR_Msk;
  SCB->VTOR = kAppBase; __DSB(); __ISB();
  __asm volatile("msr msp, %0\n cpsie i\n bx %1" :: "r"(sp), "r"(pc) : "memory");
  __builtin_unreachable();
}
bool number(char *text, uint32_t &out, int base) {
  if (!text || !*text || *text == '-' || *text == '+') return false;
  char *end; const unsigned long value = std::strtoul(text, &end, base);
  if (*end) return false; out = uint32_t(value); return true;
}
int hex(char value) {
  if (value >= '0' && value <= '9') return value - '0';
  if (value >= 'a' && value <= 'f') return value - 'a' + 10;
  if (value >= 'A' && value <= 'F') return value - 'A' + 10;
  return -1;
}
void process() {
  char *save = nullptr;
  char *prefix = strtok_r(line, " ", &save), *command = strtok_r(nullptr, " ", &save);
  if (!prefix || strcmp(prefix, "SPU1") || !command) return;
  stay = true;
  if (!strcmp(command, "HELLO")) { ready(); return; }
  if (!hardwareReady) { link.println("SPU1 ERR HARDWARE"); return; }
  if (!strcmp(command, "BEGIN")) {
    uint32_t size, crc;
    char *a = strtok_r(nullptr, " ", &save), *b = strtok_r(nullptr, " ", &save);
    if (!number(a, size, 10) || !number(b, crc, 16) || strtok_r(nullptr, " ", &save) || !updater.begin(size, crc)) {
      link.println("SPU1 ERR BEGIN"); return;
    }
    receiving = true; link.println("SPU1 ACK BEGIN"); return;
  }
  if (!strcmp(command, "DATA")) {
    uint32_t offset; uint8_t bytes[kChunk];
    char *a = strtok_r(nullptr, " ", &save), *data = strtok_r(nullptr, " ", &save);
    if (!number(a, offset, 10) || !data || !*data || (strlen(data) & 1) || strlen(data) > kChunk * 2 || strtok_r(nullptr, " ", &save)) {
      link.println("SPU1 ERR DATA"); return;
    }
    const uint32_t count = strlen(data) / 2;
    for (uint32_t i = 0; i < count; ++i) {
      const int hi = hex(data[i * 2]), lo = hex(data[i * 2 + 1]);
      if (hi < 0 || lo < 0) { link.println("SPU1 ERR HEX"); return; }
      bytes[i] = uint8_t(hi * 16 + lo);
    }
    if (!updater.data(offset, bytes, count)) { link.println("SPU1 ERR OFFSET"); return; }
    link.print("SPU1 ACK DATA "); link.println(updater.offset()); return;
  }
  if (!strcmp(command, "COMMIT")) {
    StageHeader staged;
    if (!(updater.commit() || updater.staged(staged))) { link.println("SPU1 ERR VERIFY"); return; }
    link.println("SPU1 ACK COMMIT"); link.flush();
    if (!updater.install()) { link.println("SPU1 ERR INSTALL"); return; }
    receiving = false;
    link.println("SPU1 DONE"); link.flush(); delay(50); NVIC_SystemReset(); return;
  }
  if (!strcmp(command, "ABORT")) { receiving = false; link.println("SPU1 ACK ABORT"); return; }
  if (!strcmp(command, "RUN")) {
    ImageHeader image;
    if (!updater.application(image)) { link.println("SPU1 ERR NO_APP"); return; }
    link.println("SPU1 ACK RUN"); jumpApplication();
  }
  link.println("SPU1 ERR COMMAND");
}
}
void setup() {
  // Keep display/touch chip selects inactive; SPI3 is shared with artwork.
  for (uint32_t pin : {PA4, PB6, PE6}) { digitalWrite(pin, HIGH); pinMode(pin, OUTPUT); }
  digitalWrite(PC6, LOW); pinMode(PC6, OUTPUT); pinMode(PC8, INPUT_PULLUP);
  digitalWrite(PC7, LOW); pinMode(PC7, OUTPUT);
  link.begin(115200); delay(10);
  __HAL_RCC_PWR_CLK_ENABLE(); HAL_PWR_EnableBkUpAccess();
  stay = RTC->BKP0R == kEnterMagic || digitalRead(PC8) == LOW; RTC->BKP0R = 0;
  hardwareReady = (DBGMCU->IDCODE & 0xFFF) == 0x411 &&
      *reinterpret_cast<const uint16_t *>(0x1FFF7A22) == 256 && nor.begin();
  StageHeader stage; ImageHeader image;
  const bool validApp = updater.application(image);
  if (hardwareReady && updater.staged(stage) && (stage.state == kPending || !validApp)) {
    link.println("SPU1 INSTALLING"); link.flush();
    if (!updater.install()) stay = true;
  }
  if (!updater.application(image)) stay = true;
  ready(); bootAt = millis();
}
void loop() {
  while (link.available()) {
    const char c = char(link.read());
    if (c == '\r') continue;
    if (c == '\n') {
      if (!overflow) { line[used] = 0; process(); }
      else link.println("SPU1 ERR LINE");
      used = 0; overflow = false;
    } else if (used + 1 < sizeof(line)) line[used++] = c;
    else overflow = true;
  }
  if (!stay && millis() - bootAt >= 1000) jumpApplication();
  if (!receiving && millis() - lastReady >= 1000) ready();
}
