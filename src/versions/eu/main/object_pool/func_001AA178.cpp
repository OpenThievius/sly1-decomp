// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: draws each of the 37 elements of D_eu_0024B2F0 (US g_screenElements) whose mode is set (at 0x560,
// US 0x250), then the screen fade and the cycling glyph.

extern PalScreenElement* D_eu_0024B2F0[];
extern u8 D_eu_0027F700[];
extern u8 D_eu_0027CFE8[];

void DrawScreenElements(void)
{
    for (s32 i = 0; i < 37; i++) {
        PalScreenElement* element = D_eu_0024B2F0[i];
        if (element->mode != 0) {
            element->vt->draw((ScreenElement*)element);
        }
    }
    DrawScreenFade((ScreenFade*)D_eu_0027F700);
    DrawCyclingGlyphElement((CyclingGlyphElement*)D_eu_0027CFE8);
}
