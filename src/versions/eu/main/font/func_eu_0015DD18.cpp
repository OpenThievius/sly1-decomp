// SPDX-License-Identifier: CC0-1.0
#include "pal_text_reader.h"
// Sets a text reader up on the text of an id (func_eu_001DDAB0): kind 1, the inline font's method
// table, the default font, the plain flag and every colour 0xFF808080; then rewinds it.
const char* GetTextTableEntry(s32 id);
void RewindTextReader(PalTextReader* self);

PalTextReader* InitTextReaderFromTextTable(PalTextReader* self, s32 id, Font* font, s32 plain)
{
    self->kind = 1;
    self->inlineFont.vt = (const FontVt*)&g_fontMethods;
    self->start = (u8*)GetTextTableEntry(id);
    self->defaultFont = font;
    self->plain = plain;
    *(u32*)&self->inlineFontColor = 0xFF808080;
    *(u32*)&self->defaultColor = 0xFF808080;
    *(u32*)&self->baseColor = 0xFF808080;
    *(u32*)&self->color = 0xFF808080;
    RewindTextReader(self);
    return self;
}
