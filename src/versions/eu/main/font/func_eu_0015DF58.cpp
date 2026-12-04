// SPDX-License-Identifier: CC0-1.0
#include "pal_text_reader.h"
// Reads the next character of a text, first applying the markup codes before it (~colour, &font,
// ^size) unless the reader is plain.

s32 PeekTextReaderChar(PalTextReader* t, s32 i);
u8* AdvanceTextReader(PalTextReader* t, s32 n);

// AdvanceTextReader called as a function without a result, as US calls FindFontGlyph through a
// cast: this function never reads the result, and called with it, retail's registers after the
// `&` code's call differ.
static inline void SkipTextChars(PalTextReader* t, s32 n)
{
    ((void (*)(PalTextReader*, s32))AdvanceTextReader)(t, n);
}
s32 IsWideCharDigit(s32 c);

s32 ReadTextCharAnyWidth(PalTextReader* t)
{
    s32 done = t->plain;
    while (!done) {
        s32 c = PeekTextReaderChar(t, 0);
        switch (c) {
        case '~':
            if (PeekTextReaderChar(t, 1) == c) {
                SkipTextChars(t, 1);
                done = 1;
            } else if (PeekTextReaderChar(t, 1) == '.') {
                t->baseColor = t->defaultColor;
                t->color = t->baseColor;
                SkipTextChars(t, 2);
            } else {
                s32 i = 1;
                u32 v = 0;
                s32 d = PeekTextReaderChar(t, 1);
                while (d != 0 && i < 7) {
                    if ((u16)(d - '0') < 10) {
                        d = d - '0';
                    } else if ((u16)(d - 'A') < 6) {
                        d = d - 'A' + 10;
                    } else if ((u16)(d - 'a') < 6) {
                        d = d - 'a' + 10;
                    } else {
                        break;
                    }
                    v = v * 16 + d;
                    i++;
                    d = PeekTextReaderChar(t, i);
                }
                if (i >= 7) {
                    t->baseColor.r = (((v >> 16) & 0xFF) + 1) >> 1;
                    t->baseColor.g = (((v & 0xFF00) >> 8) + 1) >> 1;
                    t->baseColor.b = ((v & 0xFF) + 1) >> 1;
                    t->color = t->baseColor;
                    SkipTextChars(t, 7);
                } else {
                    t->font = t->defaultFont;
                    t->color = t->defaultColor;
                    done = 1;
                }
            }
            break;
        case '&':
            if (PeekTextReaderChar(t, 1) == c) {
                SkipTextChars(t, 1);
                done = 1;
            } else if (PeekTextReaderChar(t, 1) == '.') {
                t->font = t->defaultFont;
                t->color = t->baseColor;
                t->fontChanged = 1;
                SkipTextChars(t, 2);
            } else if (IsWideCharDigit(PeekTextReaderChar(t, 1))) {
                Font* f = (Font*)FindFontByKeyChar(PeekTextReaderChar(t, 1));
                if (f) {
                    Font* own = &t->inlineFont;
                    CopyFont(f, own);
                    SkipTextChars(t, 2);
                    Font* b = t->defaultFont;
                    f32 r = ((f32)b->height * b->sy) / ((f32)own->height * own->sy);
                    t->inlineFont.sx *= r;
                    t->inlineFont.sy *= r;
                    t->font = own;
                    Rgba4 col = t->inlineFontColor;
                    col.a = t->color.a;
                    t->color = col;
                } else {
                    t->font = t->defaultFont;
                    t->color = t->defaultColor;
                    done = 1;
                }
                t->fontChanged = 1;
            } else {
                done = 1;
            }
            break;
        case '^':
            if (PeekTextReaderChar(t, 1) == c) {
                SkipTextChars(t, 1);
                done = 1;
            } else if (PeekTextReaderChar(t, 1) == '.') {
                PopFontScale(t->font);
                SkipTextChars(t, 2);
            } else if (IsWideCharDigit(PeekTextReaderChar(t, 1)) && IsWideCharDigit(PeekTextReaderChar(t, 2))) {
                s32 a = PeekTextReaderChar(t, 1);
                s32 b = PeekTextReaderChar(t, 2);
                f32 s = (f32)(a - '0') + (f32)(b - '0') * 0.1f;
                PushFontScale(t->font, s * t->font->sx, s * t->font->sy);
                SkipTextChars(t, 3);
            } else {
                done = 1;
            }
            break;
        default:
            done = 1;
            break;
        }
    }
    s32 c = PeekTextReaderChar(t, 0);
    SkipTextChars(t, 1);
    return c;
}
