// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the entries are 12 bytes (US 44: no commentary record) and the table ends at +0x18C (US +0x5AC).
struct PalLevelEntry {
    s32 levelId;            // 0x00
    f32 timerDuration;      // 0x04
    const char* credits;    // 0x08
};

// The entry of PAL's level entry table whose level id is key, or null.
void* FindLevelEntry(s32 key)
{
    PalLevelEntry* p = (PalLevelEntry*)g_levelEntries;
    PalLevelEntry* end = (PalLevelEntry*)((u8*)g_levelEntries + 0x18C);
    do {
        if (key != p->levelId) {
            p++;
        } else {
            return p;
        }
    } while (p < end);
    return 0;
}
