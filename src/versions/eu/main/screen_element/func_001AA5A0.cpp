// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Rewrites a string into a local buffer: a character the element's font lacks becomes an escape code
// naming font 3 or font 4 (whichever has it), and a "/digits" run is wrapped in two markers; then hands
// it to SetScreenElementByteText.
s32 FormatToString(char* dst, const char* fmt, ...);
void SetScreenElementByteText(PalScreenElement* self, const char* s);

void SubstituteScreenElementGlyphs(PalScreenElement* self, u8* s)
{
    char buf[0x200];
    char* dst = buf;
    u8 c;
    while (*s != 0) {
        // A character the font lacks borrows font 3 or 4
        Font* font = self->font;
        if (font->Has(*s) == 0) {
            Font* fallbackA = GetFontById(FONT_ID_FALLBACK_A);
            if (fallbackA->Has(*s) != 0) {
                dst += FormatToString(dst, "&%c%c&.", (u8)g_fontEscapeKeys[FONT_ID_FALLBACK_A], *s);
                goto next;
            }
            Font* fallbackB = GetFontById(FONT_ID_FALLBACK_B);
            if (fallbackB->Has(*s) != 0) {
                dst += FormatToString(dst, "&%c%c&.", (u8)g_fontEscapeKeys[FONT_ID_FALLBACK_B], *s);
                goto next;
            }
        }
        // A '/' before digits: the digits in the small style
        c = *s;
        if (c == '/') {
            if ((g_charClassFlags[s[1]] & CHAR_CLASS_DIGIT) != 0) {
                dst += FormatToString(dst, "^05~b2a83d/");
                s++;
                while (*s != 0 && (g_charClassFlags[*s] & CHAR_CLASS_DIGIT) != 0) {
                    *dst++ = *s++;
                }
                dst += FormatToString(dst, "~.^.");
                s--;
            } else {
                *dst++ = c;
            }
        } else {
            *dst++ = c;
        }
    next:
        s++;
    }
    *dst = 0;
    SetScreenElementByteText(self, buf);
}
