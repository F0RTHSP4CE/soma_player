#pragma once

// Optional first-boot fallback: copy to wifi_credentials.h to preconfigure Wi-Fi.
// Saved USB-console credentials override this. The header is no longer required.
// To configure at runtime, open ESP32 USB serial at 115200 baud and type wifi.
constexpr char kWifiSsid[] = "YOUR_WIFI_SSID";
constexpr char kWifiPassword[] = "YOUR_WIFI_PASSWORD";
