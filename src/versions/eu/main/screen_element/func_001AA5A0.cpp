// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Rewrites a string into a local buffer: a character the element's font lacks becomes an escape code
// naming font 3 or font 4 (whichever has it), and a "/digits" run is wrapped in two markers; then hands
// it to func_eu_001AB238. Each escape and each plain copy is written in its own arm (jump2's
// cross-jumping merges them after reload, but global-alloc counts both): with one shared tail the
// hoisted format addresses and the string and buffer pointers take other registers.
extern u8 D_eu_00263550[];
extern char D_eu_0024E0A0[];
extern char D_eu_0024E0A8[];
extern char D_eu_0024E0B8[];
extern u8 D_eu_0024FB49[];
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
                dst += FormatToString(dst, D_eu_0024E0A0, D_eu_00263550[FONT_ID_FALLBACK_A], *s);
                goto next;
            }
            Font* fallbackB = GetFontById(FONT_ID_FALLBACK_B);
            if (fallbackB->Has(*s) != 0) {
                dst += FormatToString(dst, D_eu_0024E0A0, D_eu_00263550[FONT_ID_FALLBACK_B], *s);
                goto next;
            }
        }
        // A '/' before digits: the digits in the small style
        c = *s;
        if (c == '/') {
            if ((D_eu_0024FB49[s[1]] & CHAR_CLASS_DIGIT) != 0) {
                dst += FormatToString(dst, D_eu_0024E0A8);
                s++;
                while (*s != 0 && (D_eu_0024FB49[*s] & CHAR_CLASS_DIGIT) != 0) {
                    *dst++ = *s++;
                }
                dst += FormatToString(dst, D_eu_0024E0B8);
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
