#pragma once
#include "AntialiasedFont.h"

enum class Field : unsigned;
namespace typography {
constexpr int kBodyHeight = 48;
constexpr int kHeaderHeight = 20;
constexpr int kFooterHeight = 22;
constexpr int kListenTitleY = 86;
constexpr int kListenArtistY = 146;
constexpr int kListenStaleY = 194;
constexpr int kDescriptionY = 210;
constexpr int kDescriptionHeight = 76;
const ui::aa::Font &fieldFont(Field id, int height);
const ui::aa::Font &labelFont(unsigned size);
uint8_t fontKey(const ui::aa::Font &font);
}
