#pragma once
struct FakeSerial {
  template <typename... Args> void printf(const char *, Args...) {}
};
inline FakeSerial Serial;
