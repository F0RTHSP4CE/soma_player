#pragma once
#include <Arduino.h>

namespace player {
void wifiConsoleBegin(const char *fallbackSsid, const char *fallbackPassword);
void wifiConsolePoll();         // Arduino loop: USB terminal, never UI UART.
void wifiNetworkTick(uint32_t now); // Audio task owns WiFi begin/disconnect/scan.
bool wifiSetupActive();
bool wifiCredentialsAvailable();
bool takeDisplayUpdateRequest();
void finishDisplayUpdate();
Print &wifiLog();               // Suppresses diagnostics throughout terminal mode.
}
