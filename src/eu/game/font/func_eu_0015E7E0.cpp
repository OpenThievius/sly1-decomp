// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Draws a reader's text word-wrapped and aligned inside PAL's layout, one character at a time
// through the font's virtual calls: the lines are the layout's record (BreakTextIntoLines), or one
// line of the whole text's width when it has none.
f32 SumTextWidth(PalTextReader* self);
void SetTextDefaultColor(PalTextReader* self, LayoutRgba* color);
void RewindTextReader(PalTextReader* self);
s32 GetTextReaderOffset(PalTextReader* self);
s32 ReadTextCharAnyWidth(PalTextReader* self);
s32 IsWideCharSpace(s32 wide);

void DrawWrappedAlignedText(PalTextReader* self, TextBoxLayout* box, Vec4U* clip, PacketWriter* writer)
{
    PalTextLine single;
    PalTextLine* line;
    PalTextLine* end;
    s32 n;
    f32 x;
    f32 y;
    s32 lineStart = 1;
    s32 pending = 1;
    s32 ch;
    // The lines: the layout's record, or one line of the whole text (PAL's layout holds its line
    // record in the base's horizontalAlign word)
    PalTextLines* lineRecord = (PalTextLines*)box->horizontalAlign;
    if (lineRecord != 0) {
        s32 count = lineRecord->count;
        line = lineRecord->lines;
        end = line + count;
        n = count;
    } else {
        single.start = 0;
        single.width = SumTextWidth(self);
        line = &single;
        end = &single + 1;
        n = 1;
    }
    // The first line's y from the vertical alignment
    if (box->verticalPlacement == TEXT_ALIGN_START) {
        y = box->y;
    } else {
        f32 textHeight = (f32)n * ((f32)self->defaultFont->height * self->defaultFont->sy);
        if (box->verticalPlacement == TEXT_ALIGN_END) {
            y = (box->y + box->h) - textHeight;
        } else {
            y = box->y + (box->h - textHeight) * 0.5f;
        }
    }
    LayoutRgba color = box->color;
    SetTextDefaultColor(self, &color);
    Font* started = 0;
    s32 alignEnd = TEXT_ALIGN_END;
    // Draw each character: at each recorded line start move down a line and start at x from the
    // horizontal alignment of the line's width, skipping the spaces that begin it
    RewindTextReader(self);
    while ((ch = ReadTextCharAnyWidth(self)) != 0) {
        s32 pos = GetTextReaderOffset(self);
        if (lineStart == 0) {
            if (line < end && pos >= line->start) {
                lineStart = 1;
                pending = 1;
                y += (f32)self->defaultFont->height * self->defaultFont->sy;
            }
        }
        if (lineStart != 0) {
            if (box->verticalAlign == TEXT_ALIGN_START) {
                x = box->x;
            } else if (box->verticalAlign == alignEnd) {
                x = (box->x + box->w) - line->width;
            } else {
                x = box->x + (box->w - line->width) * 0.5f;
            }
            line++;
            lineStart = 0;
        }
        if (started == 0) {
            self->font->Begin(clip, writer);
            started = self->font;
        } else if (self->fontChanged != 0) {
            self->font->Flush(writer);
            self->fontChanged = 0;
        }
        if (pending != 0) {
            if (IsWideCharSpace(ch) != 0) {
                continue;
            }
        }
        pending = 0;
        u32 drawColor = *(u32*)&self->color;
        x += self->font->Draw(x, y, ch, drawColor, writer);
    }
    self->font->End(clip, writer);
}
