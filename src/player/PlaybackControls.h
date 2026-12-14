#pragma once

#include "EqualizerSettings.h"

namespace player {
void restorePlaybackSettings();
void setStation(int station, bool clearPreview = false);
void setVolume(int volume);
bool setEqualizer(const EqualizerSettings &settings);
bool setEqualizerBand(int band, int db);
int getDisplayBrightness();
bool setDisplayBrightness(int brightness);
}
