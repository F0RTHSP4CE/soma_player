#include "UiTypography.h"
#include "UiFields.h"
#include "Fonts.generated.h"
namespace typography {
using namespace ui::aa;
const Font &fieldFont(Field id, int height) {
  if (height <= 8) return Tiny8;
  if (id == Field::Footer || id == Field::FooterRight) return Regular22;
  return height <= 20 ? Regular20 : Regular24;
}
const Font &labelFont(unsigned size) { return size >= 3 ? Regular32 : size == 2 ? Regular24 : Tiny8; }
uint8_t fontKey(const Font &font) {
  const Font *fonts[] = {&Tiny8, &Regular20, &Regular22, &Regular24, &Regular32};
  for (uint8_t i = 0; i < sizeof(fonts) / sizeof(fonts[0]); ++i) if (&font == fonts[i]) return uint8_t(16 + i);
  return 0;
}
}
