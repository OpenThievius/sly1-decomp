// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// For an entry of -1 sets the text "<unknown>" (func_eu_001AB238); otherwise passes the entry split
// into its level (the high part) and its low byte to func_eu_001ADE38.
void SetScreenElementByteText(ScreenElement* self, const char* s);
void SetElementWideTextFromEntry(ScreenElement* self, s32 level, s32 entry);
void SetElementTextFromPackedEntry(ScreenElement* self, s32 packed)
{
    if (packed != -1) {
        SetElementWideTextFromEntry(self, packed >> 8, (u8)packed);
        return;
    }
    SetScreenElementByteText(self, "<unknown>");
}
