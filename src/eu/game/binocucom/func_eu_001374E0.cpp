// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Only in PAL: sets the vertical alignment of PAL's text layout, the word it adds at 0x1C
// (text_box_layout.h). Inline, as the layout's setters are: retail has it after them, past the
// file's static initializer, where GCC writes out the inline functions a file still calls
// (its callers come before it, so none can inline it).
inline void SetTextLayoutVerticalPlacement(TextBoxLayout* self, s32 v)
{
    ((PalTextBoxLayout*)self)->palVerticalAlign = v;
}
