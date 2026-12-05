// SPDX-License-Identifier: CC0-1.0
#include "pal_text_reader.h"
// Sets a text reader up on a 16-bit string: kind 1, the text, the default font, the inline font's
// method table (g_fontMethods), every colour 0xFF808080 and the plain flag; then rewinds it.
void RewindTextReader(PalTextReader* self);

PalTextReader* InitWideTextReader(PalTextReader* self, u16* text, Font* font, s32 plain)
{
    self->inlineFont.vt = (const FontVt*)&g_fontMethods;
    self->kind = 1;
    self->start = (u8*)text;
    self->defaultFont = font;
    *(u32*)&self->inlineFontColor = TEXT_READER_START_COLOR;
    *(u32*)&self->defaultColor = TEXT_READER_START_COLOR;
    *(u32*)&self->baseColor = TEXT_READER_START_COLOR;
    *(u32*)&self->color = TEXT_READER_START_COLOR;
    self->plain = plain;
    RewindTextReader(self);
    return self;
}
