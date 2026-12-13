#include <Arduino.h>
#include <ArduinoJson.h>
#include <HardwareSerial.h>
#include "ParallelDisplay.h"
#include "UartLoopbackProbe.h"
#include "DetentEncoder.h"

namespace {
ParallelDisplay screen;
// BTT's five-pin RS232 header exposes USART2: PA3 RX / PA2 TX.
// Header also carries board +5V, GND and reset; signals use MCU logic levels.
HardwareSerial link(PA3, PA2);
constexpr uint16_t kBackground = 0x1082, kAmber = 0xED28, kWhite = 0xEF5D;
DetentEncoder encoder;
volatile int32_t encoderDetents = 0;
uint32_t presses = 0, sequence = 0, lastPing = 0;
int32_t displayedPosition = INT32_MIN;
bool displayedButton = false;
#ifndef SOMAPLAYER_UART_LOOPBACK
uint32_t lastReply = 0;
bool displayedLink = false, sawReply = false;
#endif
uint16_t panelId = 0;
char incoming[128];
size_t incomingLength = 0;
bool discardLine = false;
uint32_t rxBytes = 0, validPongs = 0, badLines = 0;
uint32_t lastDiagnostics = 0;
#ifdef SOMAPLAYER_UART_LOOPBACK
UartLoopbackProbe loopback;
enum class ProbeResult { Waiting, Pass, Fail };
ProbeResult probeResult = ProbeResult::Waiting;
ProbeResult displayedResult = ProbeResult::Waiting;
uint32_t passedProbes = 0, failedProbes = 0;
#endif

uint8_t encoderState() {
  return ((GPIOA->IDR & GPIO_PIN_8) ? 2 : 0) | ((GPIOC->IDR & GPIO_PIN_9) ? 1 : 0);
}

void encoderChanged() {
  encoderDetents += encoder.update(encoderState());
}

void label(int x, int y, const char *text, uint8_t size = 2, uint16_t color = kWhite) {
  screen.setTextSize(size);
  screen.setTextColor(color, kBackground);
  screen.setCursor(x, y);
  screen.print(text);
}

void sendPing() {
#ifdef SOMAPLAYER_UART_LOOPBACK
  if (loopback.pending()) return;
#endif
  StaticJsonDocument<128> doc;
  doc["v"] = 1; doc["type"] = "ping"; doc["seq"] = ++sequence;
#ifdef SOMAPLAYER_UART_LOOPBACK
  loopback.start(sequence, millis());
  probeResult = ProbeResult::Waiting;
#endif
  serializeJson(doc, link); link.write('\n');
}

void receiveLink() {
  while (link.available()) {
    const char c = link.read();
    ++rxBytes;
    if (c == '\r') continue;
    if (c != '\n') {
      if (incomingLength < sizeof(incoming) - 1 && !discardLine) incoming[incomingLength++] = c;
      else discardLine = true;
      continue;
    }
    if (!discardLine && incomingLength) {
      incoming[incomingLength] = 0;
      StaticJsonDocument<192> doc;
      const auto error = deserializeJson(doc, incoming);
      if (!error && doc["v"] == 1 && doc["type"] == "pong" &&
          doc["seq"].is<uint32_t>() && doc["seq"].as<uint32_t>() <= sequence) {
        ++validPongs;
#ifdef SOMAPLAYER_UART_LOOPBACK
        if (loopback.receivePong(doc["seq"].as<uint32_t>())) {
          ++passedProbes;
          probeResult = ProbeResult::Pass;
        }
#else
        lastReply = millis(); sawReply = true;
#endif
      } else if (!error && doc["v"] == 1 && doc["type"] == "ping" && doc["seq"].is<uint32_t>()) {
#ifdef SOMAPLAYER_UART_LOOPBACK
        loopback.receivePing(doc["seq"].as<uint32_t>());
#endif
        StaticJsonDocument<128> reply;
        reply["v"] = 1; reply["type"] = "pong"; reply["seq"] = doc["seq"].as<uint32_t>();
        serializeJson(reply, link); link.write('\n');
      } else {
        ++badLines;
      }
    } else if (discardLine) {
      ++badLines;
    }
    incomingLength = 0; discardLine = false;
  }
}

void updateFields(bool force = false) {
  noInterrupts();
  const int32_t position = encoderDetents;
  interrupts();
  static bool rawPrevious = false, stablePressed = false;
  static uint32_t buttonChanged = 0;
  const bool rawPressed = digitalRead(PC8) == LOW;
  if (rawPressed != rawPrevious) { rawPrevious = rawPressed; buttonChanged = millis(); }
  if (rawPressed != stablePressed && millis() - buttonChanged >= 30) {
    stablePressed = rawPressed;
    if (stablePressed) ++presses;
  }
  if (force || position != displayedPosition || stablePressed != displayedButton) {
    displayedPosition = position; displayedButton = stablePressed;
    screen.fillRect(18, 112, 444, 76, kBackground);
    char text[64];
    snprintf(text, sizeof(text), "Encoder: %ld", static_cast<long>(position)); label(18, 116, text, 3);
    snprintf(text, sizeof(text), "Button: %s  Presses: %lu", stablePressed ? "DOWN" : "UP", static_cast<unsigned long>(presses));
    label(18, 158, text);
  }
#ifdef SOMAPLAYER_UART_LOOPBACK
  if (force || probeResult != displayedResult) {
    displayedResult = probeResult;
    screen.fillRect(18, 208, 444, 28, kBackground);
    const char *text = probeResult == ProbeResult::Pass ? "USART2 LOOPBACK: PASS" :
                       probeResult == ProbeResult::Fail ? "USART2 LOOPBACK: FAIL" : "USART2 LOOPBACK: testing...";
    const uint16_t color = probeResult == ProbeResult::Pass ? 0x07E0 :
                           probeResult == ProbeResult::Fail ? 0xF800 : kAmber;
    label(18, 210, text, 2, color);
  }
#else
  const bool connected = sawReply && millis() - lastReply < 6000;
  if (force || connected != displayedLink) {
    displayedLink = connected;
    screen.fillRect(18, 208, 444, 28, kBackground);
    label(18, 210, connected ? "USART2: ESP32 responding" : "USART2: waiting for ESP32", 2, kAmber);
  }
#endif
  if (force || millis() - lastDiagnostics >= 1000) {
    lastDiagnostics = millis();
    screen.fillRect(18, 237, 444, 18, kBackground);
    char counters[96];
#ifdef SOMAPLAYER_UART_LOOPBACK
    snprintf(counters, sizeof(counters), "TX:%lu RX:%lu PASS:%lu FAIL:%lu BAD:%lu",
             static_cast<unsigned long>(sequence), static_cast<unsigned long>(rxBytes),
             static_cast<unsigned long>(passedProbes), static_cast<unsigned long>(failedProbes),
             static_cast<unsigned long>(badLines));
#else
    snprintf(counters, sizeof(counters), "TX:%lu RX:%lu OK:%lu BAD:%lu",
             static_cast<unsigned long>(sequence), static_cast<unsigned long>(rxBytes),
             static_cast<unsigned long>(validPongs), static_cast<unsigned long>(badLines));
#endif
    label(18, 238, counters, 1);
  }
}
}

void setup() {
  // Run the STM32 generic variant's 120 MHz HSI-based clock; no HSE assumption.
  pinMode(PA8, INPUT_PULLUP); pinMode(PC9, INPUT_PULLUP); pinMode(PC8, INPUT_PULLUP);
  // Disable unused peripherals and the knob LED/buzzer during bring-up.
  digitalWrite(PC6, LOW); pinMode(PC6, OUTPUT);  // BTT encoder active-signal idle level.
  digitalWrite(PC7, LOW); pinMode(PC7, OUTPUT);
  digitalWrite(PD13, LOW); pinMode(PD13, OUTPUT);
  digitalWrite(PA4, HIGH); pinMode(PA4, OUTPUT);  // SD CS.
  digitalWrite(PB6, HIGH); pinMode(PB6, OUTPUT);  // External flash CS.
  digitalWrite(PE6, HIGH); pinMode(PE6, OUTPUT);  // Touch CS (touch not yet implemented).
  delay(10);
  encoder.reset(encoderState(), SOMAPLAYER_ENCODER_DETENT_STATE);
  attachInterrupt(digitalPinToInterrupt(PA8), encoderChanged, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PC9), encoderChanged, CHANGE);
  link.begin(115200);
  panelId = screen.begin();
  label(18, 18, "SomaPlayer", 4, kAmber);
#ifdef SOMAPLAYER_UART_LOOPBACK
  label(18, 65, "Bridge RS232 RX2 to TX2", 2);
#else
  label(18, 65, "STM32F207VCT6 UI bring-up", 2);
#endif
  char panel[64];
  snprintf(panel, sizeof(panel), "LCD ID: %04X  |  480 x 320", panelId);
  label(18, 260, panel);
  screen.fillRect(0, 300, 160, 20, 0xF800);
  screen.fillRect(160, 300, 160, 20, 0x07E0);
  screen.fillRect(320, 300, 160, 20, 0x001F);
  updateFields(true);
  sendPing(); lastPing = millis();
}

void loop() {
#ifdef SOMAPLAYER_UART_LOOPBACK
  if (loopback.expire(millis())) {
    ++failedProbes;
    probeResult = ProbeResult::Fail;
  }
#endif
  receiveLink();
  updateFields();
#ifdef SOMAPLAYER_UART_LOOPBACK
  if (!loopback.pending() && millis() - lastPing >= 3000) { lastPing = millis(); sendPing(); }
#else
  if (millis() - lastPing >= 2000) { lastPing = millis(); sendPing(); }
#endif
  delay(1);
}
