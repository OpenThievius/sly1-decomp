// SPDX-License-Identifier: CC0-1.0
#include "pal_text_reader.h"
// Sets a text reader up on the text of an id (func_eu_001DDAB0): kind 1, the default font, the
// plain flag and every colour 0xFF808080; then rewinds it.
const char* GetTextTableEntry(s32 id);
void RewindTextReader(PalTextReader* self);

PalTextReader::PalTextReader(s32 id, Font* font, s32 plainText) : kind(1)
{
    start = (u8*)GetTextTableEntry(id);
    defaultFont = font;
    plain = plainText;
    *(u32*)&inlineFontColor = TEXT_READER_START_COLOR;
    *(u32*)&defaultColor = TEXT_READER_START_COLOR;
    *(u32*)&baseColor = TEXT_READER_START_COLOR;
    *(u32*)&color = TEXT_READER_START_COLOR;
    RewindTextReader(this);
}
