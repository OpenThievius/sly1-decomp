// SPDX-License-Identifier: CC0-1.0
#include "pal_text_reader.h"
// PAL: the width of the reader's text, each character (codes applied) measured in the font it is
// drawn in.
void RewindTextReader(PalTextReader* self);
s32 ReadTextCharAnyWidth(PalTextReader* self);

f32 SumTextWidth(PalTextReader* self)
{
    f32 width = 0.0f;
    RewindTextReader(self);
    s32 ch;
    while ((ch = ReadTextCharAnyWidth(self)) != 0) {
        width += self->font->Width(ch);
    }
    return width;
}
