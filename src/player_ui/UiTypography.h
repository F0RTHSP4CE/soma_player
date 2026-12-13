#pragma once
#ifndef SOMAPLAYER_UI_FONTS
#define SOMAPLAYER_UI_FONTS 1
#endif
#include "AntialiasedFont.h"

enum class Field : unsigned;
namespace typography {
constexpr int kBodyHeight = SOMAPLAYER_UI_FONTS ? 48 : 35;
constexpr int kHeaderHeight = SOMAPLAYER_UI_FONTS ? 20 : 16;
constexpr int kFooterHeight = SOMAPLAYER_UI_FONTS ? 22 : 16;
constexpr int kListenTitleY = 86;
constexpr int kListenArtistY = SOMAPLAYER_UI_FONTS ? 146 : 140;
constexpr int kListenStaleY = SOMAPLAYER_UI_FONTS ? 194 : 180;
constexpr int kDescriptionY = 210;
constexpr int kDescriptionHeight = 76;
#if SOMAPLAYER_UI_FONTS
const ui::aa::Font &fieldFont(Field id, int height);
const ui::aa::Font &labelFont(unsigned size);
uint8_t fontKey(const ui::aa::Font &font);
#endif
}
