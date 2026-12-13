#include <Arduino.h>
#include <ArduinoJson.h>
#include <HardwareSerial.h>
#include "UartLoopbackProbe.h"

#if !CONFIG_IDF_TARGET_ESP32S3
#error "Select s3_uart_poc for this ESP32-S3 UART test."
#endif

namespace {
constexpr uint8_t kUiRxPin = 13;
constexpr uint8_t kUiTxPin = 14;
HardwareSerial ui(1);
char incoming[128];
size_t length = 0;
bool discard = false;
uint32_t rxBytes = 0, rxLines = 0, goodPings = 0, goodPongs = 0, badLines = 0;
uint32_t lastStats = 0, probeSequence = 0;
uint32_t lastProbe = 0, probeStartBytes = 0, passedProbes = 0, failedProbes = 0;
UartLoopbackProbe probeState;

#ifdef SOMAPLAYER_UART_LOOPBACK
void checkLoopbackWiring() {
  Serial.println("[wire] GPIO test before UART starts; disconnect BTT signal wires.");
  // Pull down RX so a missing jumper cannot pass merely through a floating input.
  pinMode(kUiRxPin, INPUT_PULLDOWN);
  digitalWrite(kUiTxPin, LOW);
  pinMode(kUiTxPin, OUTPUT);
  bool passed = true;
  for (unsigned cycle = 0; cycle < 2; ++cycle) {
    digitalWrite(kUiTxPin, LOW);
    delay(2);
    const int low = digitalRead(kUiRxPin);
    digitalWrite(kUiTxPin, HIGH);
    delay(2);
    const int high = digitalRead(kUiRxPin);
    Serial.printf("[wire] TX GPIO%u LOW -> RX GPIO%u=%d; HIGH -> RX=%d\r\n",
                  kUiTxPin, kUiRxPin, low, high);
    passed = passed && low == LOW && high == HIGH;
  }
  digitalWrite(kUiTxPin, HIGH);
  pinMode(kUiRxPin, INPUT_PULLUP);
  pinMode(kUiTxPin, INPUT);
  Serial.printf("[wire] %s: GPIO%u -> jumper -> GPIO%u\r\n",
                passed ? "PASS" : "FAIL", kUiTxPin, kUiRxPin);
}
#endif

void status() {
  Serial.printf("UART1 RX%u/TX%u: bytes=%u lines=%u pings=%u pongs=%u bad=%u RX-level=%d PASS=%u FAIL=%u\r\n",
                kUiRxPin, kUiTxPin, rxBytes, rxLines, goodPings, goodPongs, badLines,
                digitalRead(kUiRxPin), passedProbes, failedProbes);
}

void sendProbe() {
  if (probeState.pending()) return;
  StaticJsonDocument<128> probe;
  probe["v"] = 1; probe["type"] = "ping"; probe["seq"] = ++probeSequence;
  lastProbe = millis();
  probeStartBytes = rxBytes;
  probeState.start(probeSequence, lastProbe);
  serializeJson(probe, ui); ui.write('\n');
  Serial.printf("LOOPBACK test %u sent; waiting for matching ping and pong echoes.\r\n", probeSequence);
}
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.printf("SomaPlayer UART-only POC: RX%u / TX%u, 115200 8N1\r\n", kUiRxPin, kUiTxPin);
#ifdef SOMAPLAYER_UART_LOOPBACK
  Serial.printf("AUTOMATIC LOOPBACK: disconnect BTT UART wires and bridge GPIO%u to GPIO%u.\r\n",
                kUiTxPin, kUiRxPin);
  checkLoopbackWiring();
  lastProbe = millis() - 3000;
#endif
  ui.begin(115200, SERIAL_8N1, kUiRxPin, kUiTxPin);  // RX13 <- BTT TX2; TX14 -> BTT RX2.
  Serial.println("Diagnostics enabled. Send 't' + Enter for a UART probe, '?' for counters.");
}

void loop() {
  if (probeState.expire(millis())) {
    ++failedProbes;
    Serial.printf("LOOPBACK FAIL test %u: missing matching echoes within 1000 ms; received %u bytes.\r\n",
                  probeSequence, rxBytes - probeStartBytes);
  }
#ifdef SOMAPLAYER_UART_LOOPBACK
  if (!probeState.pending() && millis() - lastProbe >= 3000) sendProbe();
#endif
  while (Serial.available()) {
    const char command = Serial.read();
    if (command == 't') sendProbe();
    if (command == '?') status();
  }
  while (ui.available()) {
    const char c = ui.read();
    ++rxBytes;
    if (c == '\r') continue;
    if (c != '\n') {
      if (length < sizeof(incoming) - 1 && !discard) incoming[length++] = c;
      else discard = true;
      continue;
    }
    ++rxLines;
    if (!discard && length) {
      incoming[length] = 0;
      StaticJsonDocument<192> doc;
      const auto error = deserializeJson(doc, incoming);
      Serial.printf("UART RX line (%u bytes): ", static_cast<unsigned>(length));
      for (size_t i = 0; i < length; ++i) {
        const uint8_t byte = incoming[i];
        if (byte >= 32 && byte < 127) Serial.write(byte);
        else Serial.printf("\\x%02X", byte);
      }
      Serial.println();
      if (!error && doc["v"] == 1 && doc["type"] == "ping" && doc["seq"].is<uint32_t>()) {
        ++goodPings;
        const uint32_t seq = doc["seq"];
        probeState.receivePing(seq);
        StaticJsonDocument<128> reply;
        reply["v"] = 1; reply["type"] = "pong"; reply["seq"] = seq;
        serializeJson(reply, ui); ui.write('\n');
        Serial.printf("UI ping %u -> pong\r\n", seq);
      } else if (!error && doc["v"] == 1 && doc["type"] == "pong" && doc["seq"].is<uint32_t>()) {
        ++goodPongs;
        const uint32_t seq = doc["seq"];
        Serial.printf("Received pong %u\r\n", seq);
        if (probeState.receivePong(seq)) {
          ++passedProbes;
          Serial.printf("LOOPBACK PASS test %u: GPIO%u TX -> jumper -> GPIO%u RX.\r\n",
                        seq, kUiTxPin, kUiRxPin);
        }
      } else {
        ++badLines;
        Serial.printf("Rejected packet: %s\r\n", error ? error.c_str() : "unexpected message");
      }
    } else if (discard) {
      ++badLines;
      Serial.println("UART RX line discarded: too long.");
    }
    length = 0; discard = false;
  }
  if (millis() - lastStats >= 2000) { lastStats = millis(); status(); }
  delay(1);
}
