// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Only in PAL: sets the vertical alignment of PAL's text layout, the word it adds at 0x1C
// (text_box_layout.h).
void SetTextLayoutVerticalPlacement(PalTextBoxLayout* self, s32 v)
{
    self->palVerticalAlign = v;
}
