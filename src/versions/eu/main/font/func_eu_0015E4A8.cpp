// SPDX-License-Identifier: CC0-1.0
#include "pal_text_reader.h"
// Only in PAL: lays the reader's text out in lines no wider than the limit (0 for no limit),
// breaking after the last space or hyphen that fits, and records each line's start and width (less
// its trailing spaces), the widest line, the line count and the text's height, for func_eu_0015E7E0.
// The newline label is shared by a newline in the text and by the two ways a line is broken.
extern "C" void* FillMemory(void* p, s32 v, s32 n);
void RewindTextReader(PalTextReader* self);
s32 GetTextReaderOffset(PalTextReader* self);
s32 PeekTextReaderChar(PalTextReader* self, s32 i);
u8* AdvanceTextReader(PalTextReader* self, s32 n);
s32 ReadTextCharAnyWidth(PalTextReader* self);
s32 IsWideCharSpace(s32 ch);

void BreakTextIntoLines(PalTextReader* self, PalTextLines* layout, f32 limit)
{
    f32 width = 0.0f;
    f32 trail = width;
    FillMemory(layout, 0, sizeof(PalTextLines));
    PalTextLine* line = layout->lines;
    PalTextLine* end = layout->lines + 32;
    RewindTextReader(self);
    s32 c;
    // Measure each character; the spaces at the end of a line (trail) are kept out of its width
    while ((c = ReadTextCharAnyWidth(self)) != 0) {
        s32 pos = GetTextReaderOffset(self);
        Font* font = self->font;
        f32 charWidth = font->vt->width((Font*)((u8*)font + font->vt->adj3), c);
        if (IsWideCharSpace(c) != 0) {
            if (c == '\n') {
            newline:
                // End the line: its width, the widest so far, and the next line's start
                if (line >= end) {
                    break;
                }
                if (width != 0.0f && trail != 0.0f) {
                    width -= trail;
                    trail = 0.0f;
                }
                line->width = width;
                line++;
                layout->width = width >? layout->width;
                width = 0.0f;
                if (line < end) {
                    line->start = pos + 1;
                }
                continue;
            }
            trail += charWidth;
            if (width != 0.0f) {
                width += charWidth;
            }
        } else {
            width += charWidth;
            trail = 0.0f;
        }
        // Past the limit: break after the last space or hyphen of the line
        if (limit == 0.0f || !(limit < width)) {
            continue;
        }
        if ((u32)layout->count >= 32) {
            break;
        }
        {
            charWidth = width - charWidth;
            f32 before = charWidth;
            s32 back = -1;
            for (;;) {
                if (pos + back < line->start) {
                    break;
                }
                s32 ch = PeekTextReaderChar(self, back - 1);
                if (ch == '\n') {
                    break;
                }
                if (IsWideCharSpace(ch) != 0 || ch == '-') {
                    width = charWidth;
                    if (IsWideCharSpace(ch) != 0) {
                        Font* spaceFont = self->font;
                        trail = (f32)spaceFont->advance * spaceFont->sx;
                    } else {
                        trail = 0.0f;
                    }
                    AdvanceTextReader(self, back);
                    pos = GetTextReaderOffset(self);
                    goto newline;
                }
                back--;
                Font* prevFont = self->font;
                charWidth -= prevFont->vt->width((Font*)((u8*)prevFont + prevFont->vt->adj3), ch);
            }
            // None: break before the character that does not fit, unless it is the line's first
            if (!(0.0f < charWidth)) {
                continue;
            }
            AdvanceTextReader(self, -1);
            width = before;
            pos = GetTextReaderOffset(self);
            goto newline;
        }
    }
    if (line < end) {
        if (width != 0.0f && trail != 0.0f) {
            width -= trail;
        }
        line->width = width;
        line++;
        layout->width = width >? layout->width;
    }
    layout->limit = limit;
    s32 count = line - layout->lines;
    layout->count = count;
    Font* base = self->defaultFont;
    layout->height = (f32)count * ((f32)base->height * base->sy);
}
