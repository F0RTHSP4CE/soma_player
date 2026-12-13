#include "IcyMetadata.h"
#include "StreamMetadataTimeline.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

struct Marker { uint32_t offset; std::string title; };
struct Result { std::vector<uint8_t> audio; std::vector<Marker> markers; };
Result demux(const std::vector<uint8_t> &wire, uint32_t interval, size_t packet) {
  IcyMetadata icy; icy.reset(interval);
  Result result;
  for (size_t at = 0; at < wire.size();) {
    const size_t available = std::min(packet, wire.size() - at);
    const uint32_t needed = icy.metadataNeeded();
    const size_t count = std::min(available, size_t(needed ? needed : icy.audioLimit(uint32_t(available))));
    assert(count);
    if (needed) {
      if (icy.metadataRead(wire.data() + at, uint32_t(count))) {
        const char *title = icy.title();
        if (title) result.markers.push_back({icy.position(), title});
      }
    } else {
      result.audio.insert(result.audio.end(), wire.begin() + at, wire.begin() + at + count);
      icy.audioRead(uint32_t(count));
    }
    at += count;
  }
  assert(icy.position() == result.audio.size());
  return result;
}
void block(std::vector<uint8_t> &wire, const std::string &text) {
  const size_t padded = (text.size() + 15) / 16 * 16;
  assert(padded <= 4080);
  wire.push_back(uint8_t(padded / 16));
  wire.insert(wire.end(), text.begin(), text.end());
  wire.resize(wire.size() + padded - text.size());
}
void synthetic() {
  std::vector<uint8_t> wire, expected;
  const std::vector<std::string> blocks = {
    "StreamTitle='Artist - Song';StreamUrl='https://example.com';", "",
    "StreamTitle='O'Brien - It's a Song';", "StreamTitle='';",
    "StreamTitle=\"Artist - Double quote\";", "StreamUrl='URL only';",
    "StreamTitle='truncated", "StreamTitle='" + std::string(4064, 'x') + "';"
  };
  for (size_t b = 0; b < blocks.size(); ++b) {
    for (unsigned i = 0; i < 19; ++i) {
      const uint8_t value = uint8_t(b * 19 + i);
      wire.push_back(value); expected.push_back(value);
    }
    block(wire, blocks[b]);
  }
  for (size_t packet : {1U, 2U, 7U, 19U, 256U, 1460U, 8192U}) {
    const auto result = demux(wire, 19, packet);
    assert(result.audio == expected && result.markers.size() == 5);
    assert(result.markers[0].offset == 19 && result.markers[0].title == "Artist - Song");
    assert(result.markers[1].offset == 57 && result.markers[1].title == "O'Brien - It's a Song");
    assert(result.markers[2].title.empty());
    assert(result.markers[3].title == "Artist - Double quote");
    assert(result.markers[4].title.size() == 4064);
    assert(demux(expected, 0, packet).audio == expected);
    // A connection ending inside metadata must not leak partial text as audio.
    auto truncated = wire; truncated.resize(truncated.size() - 100);
    const auto partial = demux(truncated, 19, packet);
    assert(partial.audio == expected && partial.markers.size() == 4);
  }
  IcyMetadata parser; parser.reset(2); parser.audioRead(2);
  const uint8_t length = 255; parser.metadataRead(&length, 1);
  assert(parser.metadataNeeded() == 4080);
  parser.reset(); assert(!parser.metadataNeeded() && parser.position() == 0);
}
void timeline() {
  StreamMetadataTimeline<int, 3> queue;
  int song = -1;
  assert(queue.push(45000, 1)); assert(queue.push(90000, 2));
  assert(!queue.take(0, 10000, 47, song));  // Prefetch alone never publishes.
  assert(!queue.take(44999, 20000, 47, song));
  assert(!queue.take(45000, 20001, 47, song));
  assert(!queue.take(46000, 20047, 47, song));
  assert(queue.take(46000, 20048, 47, song) && song == 1);
  assert(!queue.take(46000, 30000, 47, song));
  assert(!queue.take(91000, 30000, 47, song));
  assert(queue.take(91000, 30047, 47, song) && song == 2);
  // Warming/refilling can pass several markers: publish the latest reached one.
  assert(queue.push(100000, 3)); assert(queue.push(110000, 4)); assert(queue.push(120000, 5));
  assert(!queue.push(130000, 6));
  assert(!queue.take(120000, 40000, 47, song));
  assert(queue.take(120000, 40047, 47, song) && song == 5);
  assert(queue.push(130000, 6)); queue.reset();
  assert(!queue.take(140000, 50000, 47, song));
  // Both compressed-byte and millisecond counters wrap during long playback.
  assert(queue.push(UINT32_MAX - 1, 7));
  assert(!queue.take(UINT32_MAX - 2, UINT32_MAX - 10, 47, song));
  assert(!queue.take(2, UINT32_MAX - 10, 47, song));
  assert(!queue.take(2, 35, 47, song));
  assert(queue.take(2, 36, 47, song) && song == 7);
}
int main(int argc, char **argv) {
  synthetic(); timeline();
  if (argc == 4) {
    std::ifstream input(argv[1], std::ios::binary);
    assert(input.good());
    const std::vector<uint8_t> wire((std::istreambuf_iterator<char>(input)), {});
    const auto result = demux(wire, uint32_t(std::stoul(argv[2])), 257);
    std::ofstream audio(argv[3], std::ios::binary);
    audio.write(reinterpret_cast<const char *>(result.audio.data()), result.audio.size());
    assert(audio.good() && !result.markers.empty());
    std::cout << "audio_bytes=" << result.audio.size() << " markers=" << result.markers.size() << '\n';
    for (const auto &marker : result.markers) std::cout << marker.offset << ": " << marker.title << '\n';
  }
  std::cout << "ICY parser and buffered metadata timeline tests passed\n";
}
