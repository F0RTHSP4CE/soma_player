#pragma once

#include <cstdint>
#include "EqualizerSettings.h"

struct EqualizerMenuView {
  int selection = 0;
  bool editing = false;
  bool available = false;
  player::EqualizerSettings settings;
};

struct AboutMenuView {
  char wifiName[33] = "Unavailable";
  char ip[16] = "Unavailable";
  char mac[18] = "Unavailable";
};

class AdditionalMenu {
 public:
  enum Item { Equalizer, Lighting, About, kItemCount };
  static constexpr int kResetItem = player::EqualizerSettings::kBands;
  static constexpr uint32_t kIdleMs = 5000;
  static constexpr uint32_t kSubmenuIdleMs = 15000;

  int selection() const { return selection_; }
  bool visible() const { return selection_ >= 0; }
  int activeItem() const { return showingItem_ ? selection_ : -1; }
  void open(uint32_t now) {
    if (!visible()) selection_ = 0;
    touch(now);
  }
  void touch(uint32_t now) { lastActivity_ = now; }
  void turn(int detent, uint32_t now) {
    selection_ = (selection_ + detent + kItemCount) % kItemCount;
    touch(now);
  }
  void openSelected(uint32_t now) {
    showingItem_ = true;
    band_ = 0;
    editing_ = false;
    touch(now);
  }
  void back(uint32_t now) {
    showingItem_ = editing_ = false;
    touch(now);
  }
  bool turnEqualizer(int detent, uint32_t now, player::EqualizerSettings &settings) {
    touch(now);
    if (!editing_) {
      band_ = (band_ + detent + kResetItem + 1) % (kResetItem + 1);
      return false;
    }
    const int next = settings.db[band_] + detent;
    if (!player::EqualizerSettings::validDb(next)) return false;
    settings.db[band_] = next;
    return true;
  }
  bool pressEqualizer(uint32_t now, player::EqualizerSettings &settings) {
    touch(now);
    if (band_ != kResetItem) {
      editing_ = !editing_;
      return false;
    }
    const bool changed = !settings.flat();
    settings = {};
    return changed;
  }
  void stopEditing() { editing_ = false; }
  EqualizerMenuView equalizerView(bool available, player::EqualizerSettings settings) const {
    return {band_, editing_, available, settings};
  }
  int secondsRemaining(uint32_t now) const {
    const uint32_t elapsed = now - lastActivity_;
    return elapsed >= kIdleMs ? 0 : (kIdleMs - elapsed + 999) / 1000;
  }
  bool idle(uint32_t now) const {
    return visible() && now - lastActivity_ >= (showingItem_ ? kSubmenuIdleMs : kIdleMs);
  }
  void close() {
    selection_ = -1;
    showingItem_ = editing_ = false;
  }

 private:
  int selection_ = -1, band_ = 0;
  uint32_t lastActivity_ = 0;
  bool showingItem_ = false, editing_ = false;
};
