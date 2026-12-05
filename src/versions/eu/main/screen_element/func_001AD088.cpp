// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// For an entry of -1 sets the PAL string D_eu_0024E2D0 (func_eu_001AB238); otherwise passes the
// entry split into its level (the high part) and its low byte to func_eu_001ADE38.
extern u8 D_eu_0024E2D0[];
void SetScreenElementByteText(PalScreenElement* self, const char* s);
void SetElementWideTextFromEntry(PalScreenElement* self, s32 level, s32 entry);
void SetElementTextFromPackedEntry(PalScreenElement* self, s32 packed)
{
    if (packed != -1) {
        SetElementWideTextFromEntry(self, packed >> 8, (u8)packed);
        return;
    }
    SetScreenElementByteText(self, (const char*)D_eu_0024E2D0);
}
