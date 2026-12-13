#include "FirmwareUpdate.h"
#include <cassert>
#include <cstdio>
#include <vector>
#include <stdexcept>
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>

using namespace fwupdate;
using Bytes = std::vector<uint8_t>;
Bytes image(uint8_t seed, size_t size = 4096) {
  Bytes bytes(size);
  for (size_t i = 0; i < bytes.size(); ++i) bytes[i] = uint8_t(i + seed);
  const uint32_t vectors[] = {0x20020000, kAppBase + 0x301};
  std::memcpy(bytes.data(), vectors, sizeof(vectors));
  ImageHeader h; std::memcpy(h.magic, "SPUIAPP1", 8);
  h.board = kBoard; h.address = kAppBase; h.size = bytes.size(); h.crc = 0; h.version = 1; h.reserved = 0;
  std::memcpy(bytes.data() + kHeaderOffset, &h, sizeof(h));
  h.crc = crc(bytes.data(), bytes.size()); std::memcpy(bytes.data() + kHeaderOffset, &h, sizeof(h));
  return bytes;
}
struct Memory {
  Bytes external = Bytes(kStageEnd - kStageBase, 255), application = Bytes(kAppBytes, 255);
  int failAt = -1, mutations = 0;
  bool powered = true;
  unsigned internalErases = 0;
  bool readExternal(uint32_t at, void *data, uint32_t n) {
    if (!powered || at < kStageBase || uint64_t(at) + n > kStageEnd) return false;
    std::memcpy(data, external.data() + at - kStageBase, n); return true;
  }
  bool eraseExternal(uint32_t at, uint32_t n) {
    assert(at >= kStageBase && uint64_t(at) + n <= kStageEnd && !(at & 4095) && !(n & 4095));
    if (!powered) return false;
    const bool fail = mutations++ == failAt;
    std::memset(external.data() + at - kStageBase, 255, fail ? n / 2 : n);
    if (fail) powered = false;
    return powered;
  }
  bool writeExternal(uint32_t at, const uint8_t *data, uint32_t n) {
    assert(at >= kStageBase && uint64_t(at) + n <= kStageEnd);
    if (!powered) return false;
    const bool fail = mutations++ == failAt;
    for (uint32_t i = 0; i < (fail ? n / 2 : n); ++i) {
      auto &byte = external[at - kStageBase + i];
      assert((byte & data[i]) == data[i]); byte &= data[i];
    }
    if (fail) powered = false;
    return powered;
  }
  bool readApplication(uint32_t at, void *data, uint32_t n) {
    if (!powered || uint64_t(at) + n > kAppBytes) return false;
    std::memcpy(data, application.data() + at, n); return true;
  }
  bool eraseApplication() {
    if (!powered) return false;
    ++internalErases;
    const bool fail = mutations++ == failAt;
    std::memset(application.data(), 255, fail ? kAppBytes / 2 : kAppBytes);
    if (fail) powered = false;
    return powered;
  }
  bool writeApplication(uint32_t at, const uint8_t *data, uint32_t n) {
    assert(uint64_t(at) + n <= kAppBytes);
    if (!powered) return false;
    const bool fail = mutations++ == failAt;
    for (uint32_t i = 0; i < (fail ? n / 2 : n); ++i) {
      assert((application[at + i] & data[i]) == data[i]); application[at + i] &= data[i];
    }
    if (fail) powered = false;
    return powered;
  }
  void powerOn() { powered = true; failAt = -1; }
};
bool stage(Updater<Memory> &updater, const Bytes &bytes) {
  if (!updater.begin(bytes.size(), crc(bytes.data(), bytes.size()))) return false;
  for (uint32_t at = 0; at < bytes.size(); at += kChunk)
    if (!updater.data(at, bytes.data() + at, std::min(uint32_t(kChunk), uint32_t(bytes.size() - at)))) return false;
  return updater.commit();
}
int serve(const char *output) {
  Memory io; const auto original = image(1); std::copy(original.begin(), original.end(), io.application.begin());
  Updater<Memory> updater(io); std::string line; bool dropped = false;
  while (std::getline(std::cin, line)) {
    std::istringstream input(line); std::string prefix, command; input >> prefix >> command;
    if (prefix != "SPU1") continue;
    if (command == "HELLO") std::cout << "SPU1 READY 1 F207035E APP\n";
    else if (command == "BEGIN") {
      uint32_t size, checksum; input >> size >> std::hex >> checksum;
      std::cout << (updater.begin(size, checksum) ? "SPU1 ACK BEGIN\n" : "SPU1 ERR BEGIN\n");
    } else if (command == "DATA") {
      uint32_t offset; std::string hex; input >> offset >> hex;
      Bytes bytes;
      for (size_t i = 0; i < hex.size(); i += 2) bytes.push_back(uint8_t(std::stoul(hex.substr(i, 2), nullptr, 16)));
      if (!updater.data(offset, bytes.data(), bytes.size())) std::cout << "SPU1 ERR DATA\n";
      else if (!dropped) dropped = true; // Force the PC uploader to retransmit.
      else std::cout << "SPU1 ACK DATA " << updater.offset() << '\n';
    } else if (command == "COMMIT") {
      if (!updater.commit()) std::cout << "SPU1 ERR VERIFY\n";
      else {
        std::cout << "SPU1 ACK COMMIT\n" << std::flush;
        assert(updater.install()); ImageHeader header; assert(updater.application(header));
        std::ofstream file(output, std::ios::binary);
        file.write(reinterpret_cast<const char *>(io.application.data()), header.size); file.close();
        std::cout << "SPU1 DONE\n" << std::flush; return 0;
      }
    }
    std::cout << std::flush;
  }
  return 1;
}
int main(int argc, char **argv) {
  if (argc == 3 && !std::strcmp(argv[1], "--serve")) return serve(argv[2]);
  const auto old = image(1), next = image(7);
  Memory base; std::copy(old.begin(), old.end(), base.application.begin());
  Updater<Memory> initial(base); ImageHeader header;
  assert(initial.application(header));
  assert(!initial.begin(0, 0) && !initial.begin(kAppBytes + 1, 0));
  assert(initial.begin(next.size(), crc(next.data(), next.size())));
  assert(!initial.data(128, next.data(), 128));
  assert(!initial.data(UINT32_MAX, next.data(), 128));
  assert(!initial.data(0, next.data(), 129));
  assert(initial.data(0, next.data(), 128));
  assert(initial.data(0, next.data(), 128) && initial.offset() == 128);
  uint8_t bad[128]; std::memcpy(bad, next.data(), 128); bad[0] ^= 1;
  assert(!initial.data(0, bad, 128));
  assert(!initial.commit() && base.internalErases == 0);
  assert(stage(initial, next));
  assert(initial.install() && initial.application(header));
  assert(!std::memcmp(base.application.data(), next.data(), next.size()));
  assert(initial.install() && base.internalErases == 1); // Idempotent retry.
  for (size_t size : {1025U, 65537U, 196607U, 196608U}) {
    Memory io; Updater<Memory> updater(io); const auto boundary = image(9, size);
    assert(stage(updater, boundary) && updater.install() && updater.application(header));
    assert(!std::memcmp(io.application.data(), boundary.data(), boundary.size()));
  }

  // Interrupted reception never modifies the application. Only complete,
  // committed and re-read valid staging images may reach internal erasure.
  for (int cut = 0; cut < 38; ++cut) {
    Memory io; std::copy(old.begin(), old.end(), io.application.begin()); io.failAt = cut;
    Updater<Memory> updater(io); stage(updater, next);
    assert(io.internalErases == 0); io.powerOn();
    Updater<Memory> rebooted(io); assert(rebooted.application(header));
    StageHeader staged;
    if (rebooted.staged(staged)) assert(rebooted.install());
    assert(rebooted.application(header));
  }
  Memory stagedMemory;
  std::copy(old.begin(), old.end(), stagedMemory.application.begin());
  Updater<Memory> prepared(stagedMemory); assert(stage(prepared, next));
  for (int cut = 0; cut < 20; ++cut) {
    Memory io = stagedMemory; io.mutations = 0; io.failAt = cut;
    Updater<Memory> updater(io); updater.install(); io.powerOn();
    Updater<Memory> rebooted(io); assert(rebooted.install() && rebooted.application(header));
    assert(!std::memcmp(io.application.data(), next.data(), next.size()));
  }
  // Corrupted data, board IDs and vectors fail before touching internal flash.
  for (uint32_t at : {0U, 4U, kHeaderOffset, kHeaderOffset + 8, kImageCrcOffset, 1000U}) {
    Memory io; auto corrupt = next; corrupt[at] ^= 1;
    Updater<Memory> updater(io);
    assert(!stage(updater, corrupt) && io.internalErases == 0);
  }
  // Even a correct CRC must not authorize the wrong board or invalid vectors.
  for (uint32_t at : {0U, 4U, kHeaderOffset + 8, kHeaderOffset + 12}) {
    Memory io; auto wrong = next;
    const uint32_t zero = 0; std::memcpy(wrong.data() + at, &zero, 4);
    std::memcpy(wrong.data() + kImageCrcOffset, &zero, 4);
    const uint32_t repaired = crc(wrong.data(), wrong.size());
    std::memcpy(wrong.data() + kImageCrcOffset, &repaired, 4);
    Updater<Memory> updater(io); assert(!stage(updater, wrong) && io.internalErases == 0);
  }
  stagedMemory.external[kStageData - kStageBase + 1000] ^= 1;
  Updater<Memory> corruptedStage(stagedMemory);
  assert(!corruptedStage.install() && stagedMemory.internalErases == 0);
  std::puts("Firmware staging, retry, range, integrity and power-loss recovery tests passed");
}
