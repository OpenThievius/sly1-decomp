// SPDX-License-Identifier: CC0-1.0
#include "pal_text_reader.h"
// Sets a text reader up on a 16-bit string: kind 1, the text, the default font, every colour
// 0xFF808080 and the plain flag; then rewinds it.
void RewindTextReader(PalTextReader* self);

PalTextReader::PalTextReader(u16* string, Font* font, s32 plainText)
{
    kind = 1;
    start = (u8*)string;
    defaultFont = font;
    *(u32*)&inlineFontColor = TEXT_READER_START_COLOR;
    *(u32*)&defaultColor = TEXT_READER_START_COLOR;
    *(u32*)&baseColor = TEXT_READER_START_COLOR;
    *(u32*)&color = TEXT_READER_START_COLOR;
    plain = plainText;
    RewindTextReader(this);
}
