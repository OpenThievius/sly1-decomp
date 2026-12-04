// SPDX-License-Identifier: CC0-1.0
#include "pal_text_reader.h"
// PAL: the width of the reader's text, each character (codes applied) measured in the font it is
// drawn in.
void RewindTextReader(PalTextReader* self);
s32 ReadTextCharAnyWidth(PalTextReader* self);

f32 SumTextWidth(PalTextReader* self)
{
    f32 total = 0.0f;
    RewindTextReader(self);
    s32 r;
    while ((r = ReadTextCharAnyWidth(self)) != 0) {
        Font* n = self->font;
        total += n->vt->width((Font*)((u8*)n + n->vt->adj3), r);
    }
    return total;
}
