// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// For an entry of -1 sets the PAL string D_eu_0024E2D0 (func_eu_001AB238); otherwise passes the
// entry split into its level (the high part) and its low byte to func_eu_001ADE38.
extern u8 D_eu_0024E2D0[];
void SetScreenElementByteText(PalScreenElement* self, const char* s);
void SetElementWideTextFromEntry(PalScreenElement* self, s32 a1, s32 a2);
void SetElementTextFromPackedEntry(PalScreenElement* a0, s32 a1)
{
    if (a1 != -1) {
        SetElementWideTextFromEntry(a0, a1 >> 8, (u8)a1);
        return;
    }
    SetScreenElementByteText(a0, (const char*)D_eu_0024E2D0);
}
