// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the same drawing, reading the bytes unsigned, with PAL's layout: its horizontal alignment in
// the base's verticalAlign word, its vertical one in palVerticalAlign.
void DrawFontString(Font* self, u8* text, PalTextBoxLayout* layout, Vec4U* clip, PacketWriter* writer)
{
    f32 penX;
    f32 penY;
    s32 atLineStart = 1;
    // (The alignment and the half held in locals are retail's register use, as in US.)
    s32 alignEnd = TEXT_ALIGN_END;
    self->Begin(clip, writer);
    // The first line's y: the top, or the text's height (one line per newline) up from the bottom
    // or centred
    if (layout->palVerticalAlign == TEXT_ALIGN_START) {
        penY = layout->y;
    } else {
        f32 textHeight = (f32)self->height * self->sy;
        u8* scan = text;
        while (*scan) {
            if (*scan++ == '\n') {
                textHeight += (f32)self->height * self->sy;
            }
        }
        if (layout->palVerticalAlign == TEXT_ALIGN_END) {
            penY = (layout->y + layout->h) - textHeight;
        } else {
            penY = layout->y + (layout->h - textHeight) * 0.5f;
        }
    }
    // Draw each line, starting it at x from the horizontal alignment of its own width
    u8* cursor = text;
    s32 byte;
    for (; (byte = *cursor) != 0; cursor = cursor + 1) {
        f32 half = 0.5f;
        s32 ch = byte & 0xff;
        u8* next = cursor + 1;
        if (ch == '\n') {
            penY += (f32)self->height * self->sy;
            atLineStart = 1;
        } else {
            if (atLineStart) {
                if (layout->verticalAlign == TEXT_ALIGN_START) {
                    penX = layout->x;
                } else {
                    u8* scan = cursor;
                    f32 lineWidth = 0.0f;
                    if (ch != 0 && ch != '\n') {
                        do {
                            lineWidth += self->Width(*scan++);
                        } while (*scan != 0 && *scan != '\n');
                    }
                    if (layout->verticalAlign == alignEnd) {
                        penX = (layout->x + layout->w) - lineWidth;
                    } else {
                        penX = layout->x + (layout->w - lineWidth) * half;
                    }
                }
                atLineStart = 0;
            }
            penX += self->Draw(penX, penY, *cursor, layout->color.value, writer);
        }
    }
    self->End(clip, writer);
}
