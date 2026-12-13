#include "DisplayUpdateBridge.h"
#include "CrlfPrint.h"
#include <Arduino.h>
#include <cstring>

namespace player {
void runDisplayUpdateBridge(HardwareSerial &link) {
  // USB logs are suppressed by WifiConsole for the entire bridge session.
  CrlfPrint terminal(Serial);
  link.print("\n{\"v\":1,\"type\":\"display_update\"}\n"); link.flush();
  terminal.println("SPU1 BRIDGE READY");
  char fromHost[384], fromDisplay[384]; size_t hostUsed = 0, displayUsed = 0;
  bool hostOverflow = false, displayOverflow = false, done = false;
  uint32_t lastHost = millis();
  while (!done && millis() - lastHost < 120000) {
    unsigned budget = 2048;
    while (Serial.available() && budget--) {
      const char c = char(Serial.read()); lastHost = millis();
      if (c == '\r') continue;
      if (c == '\n') {
        fromHost[hostUsed] = 0;
        if (!hostOverflow && !strcmp(fromHost, "SPU1 EXIT")) done = true;
        else if (!hostOverflow && !strncmp(fromHost, "SPU1 ", 5)) { link.print(fromHost); link.write('\n'); }
        else if (hostUsed || hostOverflow) terminal.println("SPU1 ERR BRIDGE_LINE");
        hostUsed = 0; hostOverflow = false;
      } else if (hostUsed + 1 < sizeof(fromHost)) fromHost[hostUsed++] = c;
      else hostOverflow = true;
    }
    budget = 2048;
    while (link.available() && budget--) {
      const char c = char(link.read());
      if (c == '\r') continue;
      if (c == '\n') {
        fromDisplay[displayUsed] = 0;
        if (!displayOverflow && !strncmp(fromDisplay, "SPU1 ", 5)) terminal.println(fromDisplay);
        displayUsed = 0; displayOverflow = false;
      } else if (displayUsed + 1 < sizeof(fromDisplay)) fromDisplay[displayUsed++] = c;
      else displayOverflow = true;
    }
    delay(1);
  }
  if (!done) {
    link.print("SPU1 ABORT\nSPU1 RUN\n");
    terminal.println("SPU1 ERR BRIDGE_TIMEOUT");
  }
  terminal.println("SPU1 BRIDGE END");
}
}
