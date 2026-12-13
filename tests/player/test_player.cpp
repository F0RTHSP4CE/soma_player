#include <cassert>
#include <climits>
#include <cstring>
#include <iostream>
#include <string>
#include "PlayerProtocol.h"
#include "TrackMetadata.h"
using namespace player;

void framing() {
  LineReader input;
  for (char c : std::string("{\"type\":\"state\"}\r\n")) {
    if (c == '\n') { assert(input.push(c)); assert(!strcmp(input.text(), "{\"type\":\"state\"}")); }
    else assert(!input.push(c));
  }
  for (size_t i = 0; i < kLineBytes + 50; ++i) assert(!input.push('x'));
  assert(!input.push('\n'));
  for (char c : std::string("ok\n")) if (input.push(c)) assert(!strcmp(input.text(), "ok"));
  input.push('x'); input.push('\0'); assert(!input.push('\n'));
  input.push('y'); assert(input.push('\n')); assert(!strcmp(input.text(), "y"));
}
void controls() {
  UiControls ui;
  ui.turn(-1000, 1); assert(ui.desiredVolume == 0);
  ui.turn(1000, 2); assert(ui.desiredVolume == 100);
  ui.enter(0, 100); ui.turn(-1, 101); assert(ui.candidate == kStationCount - 1 && ui.desiredVolume == 100);
  ui.turn(2, 102); assert(ui.candidate == 1);
  assert(!ui.expire(10101)); assert(ui.expire(10102)); assert(!ui.tuning);
  // Cancellation does not modify an authoritative playback station.
  assert(ui.candidate == 1);
  ui.enter(2, ULONG_MAX - 5000); assert(!ui.expire(4998)); assert(ui.expire(4999));
}
void responses() {
  assert(acceptsTrackResponse(0, 0, true, 0, 1, 8));
  assert(acceptsTrackResponse(1, 8, true, 0, 1, 8));
  assert(!acceptsTrackResponse(1, 7, true, 0, 1, 8)); // Superseded preview.
  assert(!acceptsTrackResponse(2, 8, true, 0, 1, 8)); // Wrong station.
  assert(!acceptsTrackResponse(1, 8, false, 0, 1, 8)); // Tuning cancelled.
  assert(!acceptsTrackResponse(0, 8, true, 0, 1, 8));
  assert(!acceptsTrackResponse(1, 0, false, 0, 1, 0));
}
void metadata() {
  DynamicJsonDocument json(4096);
  auto parse = [&](const char *body, SongText &out) {
    const auto error = deserializeJson(json, body);
    return !error && parseCurrentSong(json.as<JsonVariantConst>(), 0, out);
  };
  SongText out;
  assert(parse(R"({"id":"groovesalad","songs":[{"title":"Current","artist":"One"},{"title":"History","artist":"Two"}]})", out));
  assert(!strcmp(out.title, "Current") && !strcmp(out.artist, "One"));
  assert(!parse(R"({"id":"dronezone","songs":[{"title":"Wrong station"}]})", out));
  assert(!strcmp(out.title, "Current")); // Failure cannot destroy cached data.
  assert(!parse(R"({"id":"groovesalad","songs":[]})", out));
  assert(!parse(R"({"id":"groovesalad","songs":[{}, {"title":"Old"}]})", out));
  assert(!parse(R"({"id":"groovesalad","songs":[{"title":123,"artist":false}]})", out));
  assert(parse(R"({"id":"groovesalad","songs":[{"artist":"Only artist"}]})", out));
  assert(out.title[0] == 0 && !strcmp(out.artist, "Only artist"));
  assert(!parse("{broken", out));
  char small[3]; copyText(small, "\xe2\x82\xac"); assert(small[0] == 0);
  char exact[4]; copyText(exact, "\xe2\x82\xac!"); assert(!strcmp(exact, "\xe2\x82\xac"));
  out = parseStreamSong("O'Brien - It's a Song - Live");
  assert(!strcmp(out.artist, "O'Brien") && !strcmp(out.title, "It's a Song - Live"));
  out = parseStreamSong("Unsplit station announcement");
  assert(!out.artist[0] && !strcmp(out.title, "Unsplit station announcement"));
  out = parseStreamSong(""); assert(!out.artist[0] && !out.title[0]);
  const std::string longArtist(55, 'a');
  out = parseStreamSong((longArtist + "\xe2\x82\xac - Title").c_str());
  assert(strlen(out.artist) == 55 && !strcmp(out.title, "Title"));
}
void escapedPacket() {
  // Worst-case JSON escapes must still fit a UART frame on both endpoints.
  char title[kTitleBytes], artist[kArtistBytes];
  memset(title, 1, sizeof(title)-1); title[sizeof(title)-1] = 0;
  memset(artist, 1, sizeof(artist)-1); artist[sizeof(artist)-1] = 0;
  DynamicJsonDocument doc(2048);
  doc["v"] = 1; doc["type"] = "track"; doc["id"] = UINT32_MAX;
  doc["station"] = "deepspaceone"; doc["metadata"] = "unavailable";
  doc["age"] = UINT32_MAX; doc["title"] = title; doc["artist"] = artist;
  std::string line; serializeJson(doc, line);
  assert(line.size() + 1 < kLineBytes);
  LineReader input;
  for (char c : line) assert(!input.push(c));
  assert(input.push('\n')); assert(line == input.text());
}
int main() {
  assert(kStationCount == 51);
  for (int i = 0; i < kStationCount; ++i) assert(stationIndex(kStations[i].id) == i);
  framing(); controls(); responses(); metadata(); escapedPacket();
  std::cout << "PASS: framing recovery, encoder modes, stale previews, songs[0], UTF-8 limits, wire bounds\n";
}
