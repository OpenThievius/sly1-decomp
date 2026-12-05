// SPDX-License-Identifier: CC0-1.0
#include "pal_text_reader.h"
// Sets a text reader up on a byte string: kind 0, the inline font's method table (g_fontMethods),
// the text, the default font, every colour 0xFF808080 and the plain flag; then rewinds it.
void RewindTextReader(PalTextReader* self);
PalTextReader* InitByteTextReader(PalTextReader* self, u8* text, Font* font, s32 plain)
{
    self->kind = 0;
    self->inlineFont.vt = (const FontVt*)&g_fontMethods;
    self->start = text;
    self->defaultFont = font;
    *(u32*)&self->inlineFontColor = TEXT_READER_START_COLOR;
    *(u32*)&self->defaultColor = TEXT_READER_START_COLOR;
    *(u32*)&self->baseColor = TEXT_READER_START_COLOR;
    *(u32*)&self->color = TEXT_READER_START_COLOR;
    self->plain = plain;
    RewindTextReader(self);
    return self;
}
