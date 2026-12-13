#include "UsbWifiConfig.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <string>

int main() {
  using namespace usbwifi;
  assert(!validSsid("", 0) && !validSsid(nullptr, 1));
  assert(validSsid(" leading and trailing ", 22));
  assert(validSsid(std::string(32, 's').c_str(), 32));
  assert(!validSsid(std::string(33, 's').c_str(), 33));
  assert(!validSsid("a\0b", 3));
  assert(validPassword("", 0));
  assert(!validPassword("1234567", 7));
  assert(validPassword("12345678", 8));
  assert(validPassword(std::string(63, ' ').c_str(), 63));
  assert(validPassword(std::string(64, 'a').c_str(), 64));
  assert(!validPassword(std::string(64, 'z').c_str(), 64));
  assert(!validPassword(std::string(65, 'a').c_str(), 65));
  assert(!validPassword("abc\0efgh", 8));

  Profile profile;
  std::strcpy(profile.ssid, "Example network"); std::strcpy(profile.password, "Example password!");
  assert(validProfile(profile));
  auto invalid = profile; invalid.magic ^= 1; assert(!validProfile(invalid));
  invalid = profile; ++invalid.version; assert(!validProfile(invalid));
  invalid = profile; invalid.mode = 3; assert(!validProfile(invalid));
  invalid = profile; std::memset(invalid.ssid, 'x', sizeof(invalid.ssid)); assert(!validProfile(invalid));
  invalid = profile; std::memset(invalid.password, 'x', sizeof(invalid.password)); assert(!validProfile(invalid));
  Profile forgotten; forgotten.mode = 2; assert(validProfile(forgotten));
  forgotten.password[0] = 'x'; assert(!validProfile(forgotten));

  Line line;
  for (char c : std::string("wifi")) assert(line.push(c) == InputEvent::None);
  assert(line.push('\r') == InputEvent::Line && !std::strcmp(line.text(), "wifi"));
  line.clear(); assert(line.push('\n') == InputEvent::None);
  assert(line.length() == 0); assert(line.push('\n') == InputEvent::Line); line.clear();
  for (char c : std::string("abc")) line.push(c);
  line.push(8); assert(!std::strcmp(line.text(), "ab"));
  line.push(127); line.push(127); line.push(127); assert(!line.length());
  for (unsigned char c : std::string("ab\xc3\xa9")) line.push(c);
  line.push(8); assert(!std::strcmp(line.text(), "ab"));
  assert(line.push(3) == InputEvent::Cancel && !line.length());
  for (unsigned i = 0; i < 97; ++i) assert(line.text()[i] == 0);
  for (int i = 0; i < 96; ++i) line.push('x');
  line.push('y'); assert(line.push('\r') == InputEvent::Overflow);
  line.clear(); assert(line.push('\n') == InputEvent::None);
  line.push('h'); assert(line.push('\n') == InputEvent::Line); assert(!std::strcmp(line.text(), "h"));
  line.clear(); line.push('s'); assert(line.push(27) == InputEvent::Cancel);
  std::cout << "PASS: SSID/password limits, open/hex keys, NVS record validation, CRLF, UTF-8 backspace, overflow recovery, cancellation and buffer wiping\n";
}
