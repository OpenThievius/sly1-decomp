// SPDX-License-Identifier: CC0-1.0
#include "pal_text_reader.h"
// Reads the next character of a text, first applying the markup codes before it (~colour, &font,
// ^size) unless the reader is plain.

s32 PeekTextReaderChar(PalTextReader* self, s32 i);
u8* AdvanceTextReader(PalTextReader* self, s32 n);

// AdvanceTextReader called as a function without a result, as US calls FindFontGlyph through a
// cast: this function never reads the result, and called with it, retail's registers after the
// `&` code's call differ.
static inline void SkipTextChars(PalTextReader* self, s32 n)
{
    ((void (*)(PalTextReader*, s32))AdvanceTextReader)(self, n);
}
s32 IsWideCharDigit(s32 c);

s32 ReadTextCharAnyWidth(PalTextReader* self)
{
    // A plain reader takes every character as it is
    s32 done = self->plain;
    while (!done) {
        s32 ch = PeekTextReaderChar(self, 0);
        switch (ch) {
        // A colour code: six hex digits, halved to the GS's range; "~." takes the default colour
        // back, "~~" gives a '~', and an unfinished code resets the font and colour and gives
        // the '~'
        case '~':
            if (PeekTextReaderChar(self, 1) == ch) {
                SkipTextChars(self, 1);
                done = 1;
            } else if (PeekTextReaderChar(self, 1) == '.') {
                self->baseColor = self->defaultColor;
                self->color = self->baseColor;
                SkipTextChars(self, 2);
            } else {
                s32 i = 1;
                u32 rgb = 0;
                s32 digit = PeekTextReaderChar(self, 1);
                while (digit != 0 && i < 7) {
                    if ((u16)(digit - '0') < 10) {
                        digit = digit - '0';
                    } else if ((u16)(digit - 'A') < 6) {
                        digit = digit - 'A' + 10;
                    } else if ((u16)(digit - 'a') < 6) {
                        digit = digit - 'a' + 10;
                    } else {
                        break;
                    }
                    rgb = rgb * 16 + digit;
                    i++;
                    digit = PeekTextReaderChar(self, i);
                }
                if (i >= 7) {
                    self->baseColor.r = (((rgb >> 16) & 0xFF) + 1) >> 1;
                    self->baseColor.g = (((rgb & 0xFF00) >> 8) + 1) >> 1;
                    self->baseColor.b = ((rgb & 0xFF) + 1) >> 1;
                    self->color = self->baseColor;
                    SkipTextChars(self, 7);
                } else {
                    self->font = self->defaultFont;
                    self->color = self->defaultColor;
                    done = 1;
                }
            }
            break;
        // A font change by a digit key, scaled to the default font's line height; "&." takes the
        // default font back, "&&" gives a '&', anything else gives the '&'
        case '&':
            if (PeekTextReaderChar(self, 1) == ch) {
                SkipTextChars(self, 1);
                done = 1;
            } else if (PeekTextReaderChar(self, 1) == '.') {
                self->font = self->defaultFont;
                self->color = self->baseColor;
                self->fontChanged = 1;
                SkipTextChars(self, 2);
            } else if (IsWideCharDigit(PeekTextReaderChar(self, 1))) {
                Font* found = (Font*)FindFontByKeyChar(PeekTextReaderChar(self, 1));
                if (found) {
                    Font* own = &self->inlineFont;
                    CopyFont(found, own);
                    SkipTextChars(self, 2);
                    Font* b = self->defaultFont;
                    f32 ratio = ((f32)b->height * b->sy) / ((f32)own->height * own->sy);
                    self->inlineFont.sx *= ratio;
                    self->inlineFont.sy *= ratio;
                    self->font = own;
                    Rgba4 col = self->inlineFontColor;
                    col.a = self->color.a;
                    self->color = col;
                } else {
                    self->font = self->defaultFont;
                    self->color = self->defaultColor;
                    done = 1;
                }
                self->fontChanged = 1;
            } else {
                done = 1;
            }
            break;
        // A scale of d.d times the current one; "^." takes it back, "^^" gives a '^'
        case '^':
            if (PeekTextReaderChar(self, 1) == ch) {
                SkipTextChars(self, 1);
                done = 1;
            } else if (PeekTextReaderChar(self, 1) == '.') {
                PopFontScale(self->font);
                SkipTextChars(self, 2);
            } else if (IsWideCharDigit(PeekTextReaderChar(self, 1)) && IsWideCharDigit(PeekTextReaderChar(self, 2))) {
                s32 units = PeekTextReaderChar(self, 1);
                s32 b = PeekTextReaderChar(self, 2);
                f32 scale = (f32)(units - '0') + (f32)(b - '0') * 0.1f;
                PushFontScale(self->font, scale * self->font->sx, scale * self->font->sy);
                SkipTextChars(self, 3);
            } else {
                done = 1;
            }
            break;
        // Any other character is the result
        default:
            done = 1;
            break;
        }
    }
    s32 ch = PeekTextReaderChar(self, 0);
    SkipTextChars(self, 1);
    return ch;
}
