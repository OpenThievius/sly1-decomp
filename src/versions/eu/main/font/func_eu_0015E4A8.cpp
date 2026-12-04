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

void BreakTextIntoLines(PalTextReader* self, PalTextLines* t, f32 limit)
{
    f32 width = 0.0f;
    f32 trail = width;
    FillMemory(t, 0, sizeof(PalTextLines));
    PalTextLine* e = t->lines;
    PalTextLine* end = t->lines + 32;
    RewindTextReader(self);
    s32 c;
    while ((c = ReadTextCharAnyWidth(self)) != 0) {
        s32 pos = GetTextReaderOffset(self);
        Font* f = self->font;
        f32 w = f->vt->width((Font*)((u8*)f + f->vt->adj3), c);
        if (IsWideCharSpace(c) != 0) {
            if (c == '\n') {
            newline:
                if (e >= end) {
                    break;
                }
                if (width != 0.0f && trail != 0.0f) {
                    width -= trail;
                    trail = 0.0f;
                }
                e->width = width;
                e++;
                t->width = width >? t->width;
                width = 0.0f;
                if (e < end) {
                    e->start = pos + 1;
                }
                continue;
            }
            trail += w;
            if (width != 0.0f) {
                width += w;
            }
        } else {
            width += w;
            trail = 0.0f;
        }
        if (limit == 0.0f || !(limit < width)) {
            continue;
        }
        if ((u32)t->count >= 32) {
            break;
        }
        {
            w = width - w;
            f32 before = w;
            s32 k = -1;
            for (;;) {
                if (pos + k < e->start) {
                    break;
                }
                s32 ch = PeekTextReaderChar(self, k - 1);
                if (ch == '\n') {
                    break;
                }
                if (IsWideCharSpace(ch) != 0 || ch == '-') {
                    width = w;
                    if (IsWideCharSpace(ch) != 0) {
                        Font* s = self->font;
                        trail = (f32)s->advance * s->sx;
                    } else {
                        trail = 0.0f;
                    }
                    AdvanceTextReader(self, k);
                    pos = GetTextReaderOffset(self);
                    goto newline;
                }
                k--;
                Font* g = self->font;
                w -= g->vt->width((Font*)((u8*)g + g->vt->adj3), ch);
            }
            if (!(0.0f < w)) {
                continue;
            }
            AdvanceTextReader(self, -1);
            width = before;
            pos = GetTextReaderOffset(self);
            goto newline;
        }
    }
    if (e < end) {
        if (width != 0.0f && trail != 0.0f) {
            width -= trail;
        }
        e->width = width;
        e++;
        t->width = width >? t->width;
    }
    t->limit = limit;
    s32 n = e - t->lines;
    t->count = n;
    Font* d = self->defaultFont;
    t->height = (f32)n * ((f32)d->height * d->sy);
}
