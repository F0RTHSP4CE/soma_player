#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace usbwifi {
inline bool validSsid(const char *text, size_t length) {
  return text && length && length <= 32 && !std::memchr(text, 0, length);
}
inline bool validPassword(const char *text, size_t length) {
  if (!length) return true; // Explicit open network.
  if (!text) return false;
  if (std::memchr(text, 0, length)) return false;
  if (length >= 8 && length <= 63) return true;
  if (length != 64) return false;
  for (size_t i = 0; i < length; ++i)
    if (!((text[i] >= '0' && text[i] <= '9') || (text[i] >= 'a' && text[i] <= 'f') ||
          (text[i] >= 'A' && text[i] <= 'F'))) return false;
  return true;
}
struct Profile {
  uint32_t magic = 0x53574649, version = 1;
  char ssid[33] = {}, password[65] = {};
  uint8_t mode = 1, reserved = 0; // 1 credentials, 2 deliberately unconfigured.
};
static_assert(sizeof(Profile) == 108, "Persistent Wi-Fi profile layout");
inline bool validProfile(const Profile &profile) {
  if (profile.magic != 0x53574649 || profile.version != 1 || profile.reserved ||
      !std::memchr(profile.ssid, 0, sizeof(profile.ssid)) ||
      !std::memchr(profile.password, 0, sizeof(profile.password))) return false;
  if (profile.mode == 2) return !profile.ssid[0] && !profile.password[0];
  return profile.mode == 1 && validSsid(profile.ssid, std::strlen(profile.ssid)) &&
         validPassword(profile.password, std::strlen(profile.password));
}
inline void wipe(void *data, size_t length) {
  auto *bytes = static_cast<volatile uint8_t *>(data);
  while (length--) *bytes++ = 0;
}
enum class InputEvent { None, Line, Overflow, Cancel };
class Line {
 public:
  InputEvent push(uint8_t byte) {
    if (byte == '\n' && skipLf_) { skipLf_ = false; return InputEvent::None; }
    skipLf_ = false;
    if (byte == 3 || byte == 27) { clear(); return InputEvent::Cancel; }
    if (byte == '\r' || byte == '\n') {
      skipLf_ = byte == '\r';
      return overflow_ ? InputEvent::Overflow : InputEvent::Line;
    }
    if (byte == 8 || byte == 127) {
      if (!overflow_ && length_) {
        do { --length_; } while (length_ && (uint8_t(text_[length_]) & 0xC0) == 0x80);
        text_[length_] = 0;
      }
    } else if (byte >= 32) {
      if (length_ + 1 < sizeof(text_) && !overflow_) { text_[length_++] = byte; text_[length_] = 0; }
      else overflow_ = true;
    }
    return InputEvent::None;
  }
  const char *text() const { return text_; }
  size_t length() const { return length_; }
  void clear() { wipe(text_, sizeof(text_)); length_ = 0; overflow_ = false; }
 private:
  char text_[97] = {};
  size_t length_ = 0;
  bool overflow_ = false, skipLf_ = false;
};
}
