// SPDX-License-Identifier: CC0-1.0
#include "pal_text_reader.h"
// Sets a text reader up on a 16-bit string: kind 1, the text, the default font, the inline font's
// method table (D_eu_0024CA50), every colour 0xFF808080 and the plain flag; then rewinds it.
extern u8 D_eu_0024CA50[];
void RewindTextReader(PalTextReader* self);

PalTextReader* InitWideTextReader(PalTextReader* self, u16* text, Font* font, s32 plain)
{
    self->inlineFont.vt = (const FontVt*)D_eu_0024CA50;
    self->kind = 1;
    self->start = (u8*)text;
    self->defaultFont = font;
    *(u32*)&self->inlineFontColor = 0xFF808080;
    *(u32*)&self->defaultColor = 0xFF808080;
    *(u32*)&self->baseColor = 0xFF808080;
    *(u32*)&self->color = 0xFF808080;
    self->plain = plain;
    RewindTextReader(self);
    return self;
}
