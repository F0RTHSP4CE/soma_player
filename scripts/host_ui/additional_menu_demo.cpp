#include "AdditionalMenu.h"
#include "ArtworkFormat.h"
#include "EncoderButton.h"
#include "KnobLeds.h"
#include "ParallelDisplay.h"
#include "StationArtwork.h"
#include "StationPresets.h"
#include <ArduinoJson.h>
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <fstream>

void setup();
void loop();

namespace {
constexpr int kWidth = 480, kHeight = 320;
using Frame = std::array<uint16_t, kWidth * kHeight>;
Frame frame{};
std::ifstream artworkFile;
int reportedBass = 0;
int reportedBrightness = 75;
int appliedBrightness = 100;
bool wifiOnline = true;

void capture(const char *name) {
  std::ofstream out(name, std::ios::binary);
  out << "P6\n" << kWidth << ' ' << kHeight << "\n255\n";
  for (uint16_t color : frame) {
    const unsigned r = color >> 11, g = (color >> 5) & 63, b = color & 31;
    const unsigned char rgb[] = {static_cast<unsigned char>((r << 3) | (r >> 2)),
                                 static_cast<unsigned char>((g << 2) | (g >> 4)),
                                 static_cast<unsigned char>((b << 3) | (b >> 2))};
    out.write(reinterpret_cast<const char *>(rgb), sizeof(rgb));
  }
  assert(out);
}

void checkCountdownChange(const Frame &before) {
  constexpr int top = 68 * kWidth, bottom = 88 * kWidth;
  assert(std::equal(before.begin(), before.begin() + top, frame.begin()));
  assert(!std::equal(before.begin() + top, before.begin() + bottom, frame.begin() + top));
  assert(std::equal(before.begin() + bottom, before.end(), frame.begin() + bottom));
}

void feedState() {
  host::serialIn = R"({"v":1,"type":"state","station":"groovesalad","volume":10,"status":"playing","eq":[)" +
                   std::to_string(reportedBass) + R"(,0,0],"brightness":)" + std::to_string(reportedBrightness);
  host::serialIn += wifiOnline ? R"(,"wifi":true,"rssi":-63,"ssid":"Studio Wi-Fi","ip":"192.0.2.42")" : R"(,"wifi":false)";
  host::serialIn += R"(,"mac":"02:53:4F:4D:41:01"})" "\n";
  host::serialRead = 0;
}

bool eqHeaderHasInk(int left, int right) {
  for (int y = 12; y < 32; ++y) {
    const auto row = frame.begin() + y * kWidth;
    if (std::find(row + left, row + right, 0xED28) != row + right) return true;
  }
  return false;
}

void advance(uint32_t ms) {
  for (uint32_t elapsed = 0; elapsed < ms; ++elapsed) {
    ++host::now;
    if (host::now % 1000 == 0) feedState();
    loop();
  }
}

void turn(bool clockwise) {
  const uint8_t states[] = {3, 2, 0, 1};
  for (unsigned step = 1; step <= 4; ++step) {
    const uint8_t state = states[clockwise ? step % 4 : 4 - step];
    gpioA.IDR = state & 2 ? GPIO_PIN_8 : 0;
    gpioC.IDR = state & 1 ? GPIO_PIN_9 : 0;
    host::encoderInterrupt();
  }
  advance(1);
}

void releaseButton() {
  host::buttonDown = false;
  advance(80);
}

void tap() {
  host::buttonDown = true;
  advance(80);
  releaseButton();
}

void openMenu() {
  host::buttonDown = true;
  advance(EncoderButton::kHoldMs + 50);
  releaseButton();
}
}

uint16_t ParallelDisplay::begin() { ready_ = true; return 0; }
void ParallelDisplay::setBrightness(uint8_t percent) { appliedBrightness = percent; }
size_t ParallelDisplay::write(uint8_t byte) { return Adafruit_GFX::write(byte); }
void ParallelDisplay::drawPixel(int16_t x, int16_t y, uint16_t color) {
  if (x >= 0 && x < kWidth && y >= 0 && y < kHeight) frame[y * kWidth + x] = color;
}
void ParallelDisplay::fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) {
  for (int row = y; row < y + h; ++row)
    for (int column = x; column < x + w; ++column) drawPixel(column, row, color);
}
void ParallelDisplay::blitRgb565(int16_t x, int16_t y, int16_t w, int16_t h,
                               const uint16_t *pixels, uint8_t step) {
  for (int row = 0; row < h; row += step)
    for (int column = 0; column < w; column += step)
      drawPixel(x + column / step, y + row / step, pixels[row * w + column]);
}

bool KnobLeds::begin() { return true; }
void KnobLeds::update(uint32_t) {}
bool beginStationArtwork() { return bool(artworkFile); }
const uint16_t *stationArtwork(const char *id) {
  const int index = player::stationIndex(id);
  if (index < 0) return nullptr;
  artworkFile.seekg(artwork::kHeaderBytes + index * artwork::kImageBytes);
  static std::array<uint16_t, artwork::kWidth * artwork::kHeight> pixels;
  for (uint16_t &pixel : pixels) {
    const int low = artworkFile.get(), high = artworkFile.get();
    if (high == EOF) return nullptr;
    pixel = uint16_t(low | (high << 8));
  }
  return pixels.data();
}

int main(int argc, char **argv) {
  assert(argc == 2);
  artworkFile.open(argv[1], std::ios::binary);
  assert(artworkFile);
  setup();
  feedState();
  host::serialIn += R"({"v":1,"type":"track","station":"groovesalad","id":0,"metadata":"fresh","title":"A Soft Place to Land","artist":"Night Tapes"})" "\n";
  advance(80);
  assert(appliedBrightness == reportedBrightness);
  const auto listening = frame;

  reportedBass = 4;
  feedState();
  advance(45);
  assert(!eqHeaderHasInk(270, 286) && eqHeaderHasInk(287, 345));
  assert(std::equal(listening.begin() + 32 * kWidth, listening.end(), frame.begin() + 32 * kWidth));
  capture("eq-on.ppm");
  reportedBass = 0;
  feedState();
  advance(45);
  assert(frame == listening);

  host::buttonDown = true;
  advance(EncoderButton::kHoldMs - 1);
  assert(frame == listening);
  advance(50);
  const auto firstTile = frame;
  assert(firstTile != listening);
  capture("menu-open.ppm");
  releaseButton();
  assert(frame == firstTile);

  turn(false);
  advance(45);
  const auto lastTile = frame;
  assert(lastTile != firstTile);
  turn(true);
  advance(45);
  assert(frame == firstTile);
  turn(true);
  advance(45);
  const auto secondTile = frame;
  assert(secondTile != firstTile && secondTile != lastTile);
  capture("menu-scrolled.ppm");

  advance(AdditionalMenu::kIdleMs - 100);
  checkCountdownChange(secondTile);
  capture("menu-countdown.ppm");
  turn(true);
  advance(100);
  assert(frame == lastTile);
  turn(true);
  advance(100);
  assert(frame == firstTile);
  advance(AdditionalMenu::kIdleMs - 102);
  checkCountdownChange(firstTile);
  advance(45);
  assert(frame == listening);
  assert(host::serialOut.find(R"("type":"volume")") == std::string::npos);
  capture("menu-dismissed.ppm");

  openMenu();
  tap();
  const auto equalizer = frame;
  assert(equalizer != lastTile && equalizer != listening);
  tap();
  turn(true);
  assert(host::serialOut.find(R"("eq":[1,0,0])") != std::string::npos);
  for (int i = 0; i < 10; ++i) turn(true);
  advance(50);
  assert(host::serialOut.find(R"("eq":[6,0,0])") != std::string::npos);
  assert(frame != equalizer);
  assert(!eqHeaderHasInk(270, 345));
  reportedBass = 6;
  feedState();
  advance(45);
  assert(!eqHeaderHasInk(270, 286) && eqHeaderHasInk(287, 345));
  capture("equalizer-edit.ppm");
  tap();
  turn(false);
  const auto resetStart = host::serialOut.size();
  tap();
  assert(host::serialOut.find(R"("eq":[0,0,0])", resetStart) != std::string::npos);
  assert(!eqHeaderHasInk(270, 286) && eqHeaderHasInk(287, 345));
  reportedBass = 0;
  feedState();
  advance(45);
  assert(!eqHeaderHasInk(270, 345));
  assert(host::serialOut.find(R"("type":"volume")") == std::string::npos);
  openMenu();
  assert(frame == firstTile);

  turn(true);
  tap();
  const auto lighting = frame;
  turn(false);
  turn(false);
  advance(80);
  assert(appliedBrightness == 65 && frame != lighting);
  assert(host::serialOut.find(R"("type":"set_brightness")") == std::string::npos);
  capture("lighting.ppm");
  advance(300);
  const auto commandType = host::serialOut.find(R"("type":"set_brightness")");
  assert(commandType != std::string::npos);
  assert(host::serialOut.find(R"("type":"set_brightness")", commandType + 1) == std::string::npos);
  const auto commandStart = host::serialOut.rfind('\n', commandType) + 1;
  StaticJsonDocument<256> request;
  assert(!deserializeJson(request, host::serialOut.c_str() + commandStart));
  assert(request["value"] == 65);
  reportedBrightness = request["value"];
  feedState();
  host::serialIn = R"({"v":1,"type":"ack","id":)" + std::to_string(request["id"].as<unsigned>()) + "}\n" + host::serialIn;
  advance(45);
  assert(appliedBrightness == 65);
  tap();
  assert(frame == secondTile);

  turn(true);
  tap();
  const auto onlineAbout = frame;
  capture("about.ppm");
  wifiOnline = false;
  feedState();
  advance(45);
  assert(frame != onlineAbout);
  wifiOnline = true;
  feedState();
  advance(45);
  assert(frame == onlineAbout);
  openMenu();
  assert(frame == lastTile);
  advance(AdditionalMenu::kIdleMs + 50);
  assert(frame == listening);

  host::buttonDown = true;
  advance(EncoderButton::kHoldMs + 50);
  assert(frame == firstTile);
  advance(AdditionalMenu::kIdleMs + 50);
  releaseButton();
  assert(frame == listening);

  tap();
  turn(true);
  advance(45);
  openMenu();
  turn(true);
  advance(45);
  const auto tuningMenu = frame;
  advance(1200);
  checkCountdownChange(tuningMenu);
  tap();
  assert(frame != tuningMenu);
  tap();
  assert(frame == tuningMenu);
  assert(host::serialOut.find(R"("type":"select")") == std::string::npos);
  advance(AdditionalMenu::kIdleMs + 50);
  tap();
  const auto command = host::serialOut.find(R"("type":"select")");
  assert(command != std::string::npos);
  assert(host::serialOut.find(R"("station":"dronezone")", command) < host::serialOut.find('\n', command));
  std::puts("PASS: menu wrapping, countdown, EQ, display brightness, live network details, screen restoration and tuning taps");
}
