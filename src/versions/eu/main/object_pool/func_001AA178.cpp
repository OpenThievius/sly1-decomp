// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: draws each of the 37 elements of g_screenElements whose mode is set (at 0x560,
// US 0x250), then the screen fade and the cycling glyph.

void DrawScreenElements(void)
{
    for (s32 i = 0; i < SCREEN_ELEMENT_COUNT; i++) {
        PalScreenElement* element = ((PalScreenElement**)g_screenElements)[i];
        if (element->mode != 0) {
            element->vt->draw((ScreenElement*)element);
        }
    }
    DrawScreenFade(&g_screenFade);
    DrawCyclingGlyphElement(&g_cyclingGlyphElement);
}
