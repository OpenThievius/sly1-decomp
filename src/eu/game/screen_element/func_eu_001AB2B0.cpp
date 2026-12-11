// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Only in PAL: sets the element's 16-bit text: a string that is set and not empty (GetWideStringLength,
// its length) is copied to the text at +0x8, laid out at the element's font scale into the line
// record at +0x408, and the size taken from the record; otherwise the text is cleared and the
// size is zero.
void SetScreenElementSize(ScreenElement* self, f32 x, f32 y);
u32 GetWideStringLength(const u16* s);
void* CopyWideString(void* dst, const u16* src);
void BreakTextIntoLines(PalTextReader* reader, PalTextLines* lines, f32 width);

void SetScreenElementWideText(ScreenElement* self, u16* s)
{
    if (s != 0 && GetWideStringLength(s) != 0) {
        CopyWideString(self->wideText, s);
        f32 scale = self->scale;
        PushFontScale(self->font, scale, scale);
        PalTextReader reader(self->wideText, self->font, 0);
        BreakTextIntoLines(&reader, &self->lines, 0.0f);
        SetScreenElementSize(self, self->lines.width, self->lines.height);
        PopFontScale(self->font);
    } else {
        self->wideText[0] = 0;
        SetScreenElementSize(self, 0.0f, 0.0f);
    }
}
