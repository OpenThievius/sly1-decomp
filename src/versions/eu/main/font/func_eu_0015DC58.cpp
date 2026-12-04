// SPDX-License-Identifier: CC0-1.0
#include "pal_text_reader.h"
// Sets a text reader up on a byte string: kind 0, the inline font's method table (D_eu_0024CA50),
// the text, the default font, every colour 0xFF808080 and the plain flag; then rewinds it.
extern u8 D_eu_0024CA50[];
void RewindTextReader(PalTextReader* self);
PalTextReader* InitByteTextReader(PalTextReader* self, u8* text, Font* font, s32 plain)
{
    self->kind = 0;
    self->inlineFont.vt = (const FontVt*)D_eu_0024CA50;
    self->start = text;
    self->defaultFont = font;
    *(u32*)&self->inlineFontColor = 0xFF808080;
    *(u32*)&self->defaultColor = 0xFF808080;
    *(u32*)&self->baseColor = 0xFF808080;
    *(u32*)&self->color = 0xFF808080;
    self->plain = plain;
    RewindTextReader(self);
    return self;
}
