// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Only in PAL: sets the element's 16-bit text: a string that is set and not empty (GetWideStringLength,
// its length) is copied to the text at +0x8, laid out at the element's font scale into the line
// record at +0x408, and the size taken from the record; otherwise the text is cleared and the
// size is zero.
void SetScreenElementSize(PalScreenElement* self, f32 x, f32 y);
s32 GetWideStringLength(u16* s);
u16* CopyWideString(u16* dst, u16* src);
void InitWideTextReader(PalTextReader* reader, u16* text, Font* font, s32 zero);
void BreakTextIntoLines(PalTextReader* reader, PalTextLines* lines, f32 width);

void SetScreenElementWideText(PalScreenElement* self, u16* s)
{
    PalTextReader reader;
    if (s != 0 && GetWideStringLength(s) != 0) {
        CopyWideString(self->text, s);
        f32 scale = self->scale;
        PushFontScale(self->font, scale, scale);
        InitWideTextReader(&reader, self->text, self->font, 0);
        BreakTextIntoLines(&reader, &self->lines, 0.0f);
        SetScreenElementSize(self, self->lines.width, self->lines.height);
        PopFontScale(self->font);
    } else {
        self->text[0] = 0;
        SetScreenElementSize(self, 0.0f, 0.0f);
    }
}
