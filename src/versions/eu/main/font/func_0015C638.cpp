// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the same drawing, reading the bytes unsigned, with PAL's layout: its horizontal alignment in
// the base's verticalAlign word, its vertical one in palVerticalAlign.
void DrawFontString(Font* self, u8* str, PalTextBoxLayout* box, Vec4U* clip, PacketWriter* writer)
{
    f32 x;
    f32 y;
    s32 first = 1;
    s32 right = 2;
    self->vt->begin((Font*)((u8*)self + self->vt->adj4), clip, writer);
    // The first line's y: the top, or the text's height (one line per newline) up from the bottom
    // or centred
    if (box->palVerticalAlign == 0) {
        y = box->y;
    } else {
        f32 height = (f32)self->height * self->sy;
        u8* scan = str;
        while (*scan) {
            if (*scan++ == 10) {
                height += (f32)self->height * self->sy;
            }
        }
        if (box->palVerticalAlign == 2) {
            y = (box->y + box->h) - height;
        } else {
            y = box->y + (box->h - height) * 0.5f;
        }
    }
    // Draw each line, starting it at x from the horizontal alignment of its own width
    u8* p = str;
    s32 v;
    for (; (v = *p) != 0; p = p + 1) {
        f32 half = 0.5f;
        s32 ch = v & 0xff;
        u8* next = p + 1;
        if (ch == 10) {
            y += (f32)self->height * self->sy;
            first = 1;
        } else {
            if (first) {
                if (box->verticalAlign == 0) {
                    x = box->x;
                } else {
                    u8* scan = p;
                    x = 0.0f;
                    if (ch != 0 && ch != 10) {
                        do {
                            x += self->vt->width((Font*)((u8*)self + self->vt->adj3), *scan++);
                        } while (*scan != 0 && *scan != 10);
                    }
                    if (box->verticalAlign == right) {
                        x = (box->x + box->w) - x;
                    } else {
                        x = box->x + (box->w - x) * half;
                    }
                }
                first = 0;
            }
            x += self->vt->draw(x, y, (Font*)((u8*)self + self->vt->adj6), *p, box->color.value, writer);
        }
    }
    self->vt->end((Font*)((u8*)self + self->vt->adj7), clip, writer);
}
