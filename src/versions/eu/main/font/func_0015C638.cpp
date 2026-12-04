// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the same drawing, reading the bytes unsigned, with PAL's layout: its horizontal alignment in
// the base's verticalAlign word, its vertical one in palVerticalAlign.
void DrawFontString(Font* self, u8* str, PalTextBoxLayout* box, Vec4U* clip, PacketWriter* s)
{
    f32 x;
    f32 y;
    s32 first = 1;
    s32 right = 2;
    self->vt->begin((Font*)((u8*)self + self->vt->adj4), clip, s);
    if (box->palVerticalAlign == 0) {
        y = box->y;
    } else {
        f32 height = (f32)self->height * self->sy;
        u8* q = str;
        while (*q) {
            if (*q++ == 10) {
                height += (f32)self->height * self->sy;
            }
        }
        if (box->palVerticalAlign == 2) {
            y = (box->y + box->h) - height;
        } else {
            y = box->y + (box->h - height) * 0.5f;
        }
    }
    u8* p = str;
    s32 v;
    for (; (v = *p) != 0; p = p + 1) {
        f32 half = 0.5f;
        s32 c = v & 0xff;
        u8* next = p + 1;
        if (c == 10) {
            y += (f32)self->height * self->sy;
            first = 1;
        } else {
            if (first) {
                if (box->verticalAlign == 0) {
                    x = box->x;
                } else {
                    u8* q = p;
                    x = 0.0f;
                    if (c != 0 && c != 10) {
                        do {
                            x += self->vt->width((Font*)((u8*)self + self->vt->adj3), *q++);
                        } while (*q != 0 && *q != 10);
                    }
                    if (box->verticalAlign == right) {
                        x = (box->x + box->w) - x;
                    } else {
                        x = box->x + (box->w - x) * half;
                    }
                }
                first = 0;
            }
            x += self->vt->draw(x, y, (Font*)((u8*)self + self->vt->adj6), *p, box->color.value, s);
        }
    }
    self->vt->end((Font*)((u8*)self + self->vt->adj7), clip, s);
}
