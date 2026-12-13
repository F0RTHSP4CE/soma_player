#include "UiTextField.h"
#include <cassert>
#include <cstring>
#include <iostream>

int main() {
  char visible[128], other[128];
  ui::formatFieldText(visible, "A long title that should wrap across lines", 12, 2);
  assert(!std::strcmp(visible, "A long title\nthat shou..."));
  ui::formatFieldText(visible, "Same visible beginning then first hidden ending", 16, 1);
  ui::formatFieldText(other, "Same visible beginning then another hidden ending", 16, 1);
  assert(!std::strcmp(visible, other));
  ui::formatFieldText(visible, "caf\xc3\xa9\nname", 20, 1);
  assert(!std::strcmp(visible, "caf? name"));

  ui::TextFieldCache title, artist;
  ui::FieldStyle style{152, 98, 316, 35, 0xFFFF, 0x1082, 2};
  assert(!title.matches(style, "Title"));
  title.remember(style, "Title"); artist.remember(style, "Artist");
  assert(title.matches(style, "Title"));
  assert(!artist.matches(style, "New artist"));
  artist.remember(style, "New artist");
  assert(title.matches(style, "Title"));  // Updating one field leaves the other valid.
  assert(!title.matches(style, "Hi"));    // A shorter label must overwrite its old field.
  title.remember(style, "Hi"); assert(title.matches(style, "Hi"));
  assert(!title.matches(style, ""));
  title.remember(style, ""); assert(title.matches(style, ""));
  auto changed = style;
  changed.color ^= 1; assert(!title.matches(changed, ""));
  changed = style; changed.background ^= 1; assert(!title.matches(changed, ""));
  changed = style; ++changed.x; assert(!title.matches(changed, ""));
  changed = style; ++changed.width; assert(!title.matches(changed, ""));
  changed = style; ++changed.size; assert(!title.matches(changed, ""));
  title.invalidate(); assert(!title.matches(style, ""));
  ui::formatFieldText(visible, nullptr, 20, 2); assert(!visible[0]);
  ui::formatFieldText(visible, "text", 0, 2); assert(!visible[0]);
  std::cout << "PASS: visible text wrapping, UTF-8 fallback, independent fields, shortening/clearing, style and layout invalidation\n";
}
