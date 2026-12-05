// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the entries are 12 bytes (US 44: no commentary record) and the table ends at +0x18C (US +0x5AC).
struct PalLevelEntry {
    s32 levelId;            // 0x00
    f32 timerDuration;      // 0x04
    const char* credits;    // 0x08
};

// The entry of PAL's level entry table whose level id is levelKey, or null.
void* FindLevelEntry(s32 levelKey)
{
    PalLevelEntry* entry = (PalLevelEntry*)g_levelEntries;
    PalLevelEntry* end = (PalLevelEntry*)g_levelEntries + LEVEL_ENTRY_COUNT;
    // The test the other way round, as US's.
    do {
        if (levelKey != entry->levelId) {
            entry++;
        } else {
            return entry;
        }
    } while (entry < end);
    return 0;
}
