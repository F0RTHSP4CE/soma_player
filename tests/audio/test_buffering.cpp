#include "AudioStartGate.h"
#include "BufferedAudioSource.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <vector>

class Network final : public AudioFileSource {
 public:
  size_t available = 0, position = 0, packet = 1460;
  unsigned blockingReads = 0;
  bool connected = true;
  uint32_t read(void *, uint32_t) override { ++blockingReads; return 0; }
  uint32_t readNonBlock(void *data, uint32_t length) override {
    const auto count = std::min(size_t(length), std::min(available, packet));
    for (size_t i = 0; i < count; ++i) static_cast<uint8_t *>(data)[i] = uint8_t(position++);
    available -= count;
    return count;
  }
  bool isOpen() override { return connected || available; }
  bool close() override { connected = false; available = 0; return true; }
};

int main() {
  using player::AudioStartGate;
  Network network;
  std::vector<uint8_t> memory(AudioStartGate::kCapacity);
  BufferedAudioSource buffer(network, memory.data(), memory.size());
  AudioStartGate gate;
  gate.reset(100);

  // A first small packet, then a long gap, must not start the decoder/audio.
  network.available = 3918;
  for (int i = 0; i < 20; ++i) assert(buffer.loop());
  assert(buffer.getFillLevel() == 3918);
  assert(!gate.readyToWarm(buffer.getFillLevel()));
  assert(!gate.readyToPlay(buffer.getFillLevel(), 44100, 44100));
  assert(!gate.timedOut(1100));
  assert(buffer.getPos() == 0);  // Prefetch is not decoder consumption.
  assert(network.blockingReads == 0);

  network.available = AudioStartGate::kStartBytes - buffer.getFillLevel() - 1;
  while (network.available) assert(buffer.loop());
  assert(!gate.readyToWarm(buffer.getFillLevel()));
  network.available = 1;
  assert(buffer.loop());
  assert(gate.readyToWarm(buffer.getFillLevel()));
  gate.startWarmup(1000, 1200);
  assert(!gate.readyToPlay(buffer.getFillLevel(), 9819, 44100));
  assert(!gate.readyToPlay(AudioStartGate::kWarmReserveBytes - 1, 9820, 44100));
  assert(!gate.readyToPlay(buffer.getFillLevel(), 9820, 0));
  assert(gate.readyToPlay(buffer.getFillLevel(), 9820, 44100));
  gate.markPlaying();
  assert(!gate.timedOut(100000));

  // Continue through a wrapped ring, checking byte order and short reads.
  size_t consumed = 0;
  auto consume = [&](size_t count) {
    std::vector<uint8_t> data(count);
    const auto got = buffer.read(data.data(), data.size());
    for (size_t i = 0; i < got; ++i) assert(data[i] == uint8_t(consumed++));
    assert(buffer.getPos() == consumed);
    return got;
  };
  assert(consume(40000) == 40000);
  network.available = memory.size();
  while (buffer.getFillLevel() < memory.size()) assert(buffer.loop());
  const auto pending = network.available;
  assert(buffer.loop());
  assert(network.available == pending);  // Full ring does not overwrite unread bytes.
  assert(consume(memory.size() + 123) == memory.size());
  assert(consume(20) == 0);
  assert(network.blockingReads == 0);

  // Playback stops before starvation, and another small burst cannot release it.
  assert(!gate.needsRefill(AudioStartGate::kLowBytes));
  assert(gate.needsRefill(AudioStartGate::kLowBytes - 1));
  gate.reset(2000);
  assert(!gate.needsRefill(0));
  assert(!gate.readyToWarm(AudioStartGate::kLowBytes));
  assert(!gate.readyToPlay(AudioStartGate::kStartBytes, 50000, 44100));
  assert(!gate.timedOut(13999));
  assert(gate.timedOut(14000));
  gate.startWarmup(50000, 15000);
  assert(!gate.timedOut(26999));
  assert(gate.timedOut(27000));

  // Counter rollover must not skip warmup or stall a timeout.
  gate.reset(UINT32_MAX - 1000);
  assert(!gate.timedOut(10998));
  assert(gate.timedOut(10999));
  gate.startWarmup(UINT32_MAX - 500, 0);
  assert(!gate.readyToPlay(AudioStartGate::kStartBytes, 1098, 8000));
  assert(gate.readyToPlay(AudioStartGate::kStartBytes, 1099, 8000));

  assert(buffer.loop());
  assert(buffer.close());
  assert(!buffer.isOpen());
  assert(buffer.getFillLevel() == 0 && buffer.getPos() == 0);
  BufferedAudioSource invalid(network, nullptr, 0);
  assert(!invalid.loop());
  uint8_t byte;
  assert(invalid.read(&byte, 1) == 0);
  std::puts("Audio buffering tests passed.");
}
