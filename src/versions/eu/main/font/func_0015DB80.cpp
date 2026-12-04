// SPDX-License-Identifier: CC0-1.0
#include "pal_text_reader.h"
// PAL: the cursor goes back to the start for either kind of text, and the fields sit 4 to 8 bytes
// later (pal_text_reader.h).
void RewindTextReader(PalTextReader* self)
{
    if (self->kind == 0) {
        self->cur = self->start;
    } else if (self->kind == 1) {
        self->cur = self->start;
    }
    self->font = self->defaultFont;
    // the packed word copies, as in US
    *(U32P*)&self->baseColor = *(U32P*)&self->defaultColor;
    *(U32P*)&self->color = *(U32P*)&self->baseColor;
    self->fontChanged = 0;
}
