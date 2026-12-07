// SPDX-License-Identifier: CC0-1.0
#include "pal_level_info.h"
// The level with the id ((episode << 8) | level), or 0. PAL: over PAL's level table, whose entries
// are 0xAC bytes (pal_level_info.h).

void* FindLevelInfo(s32 id)
{
    PalLevelInfo* level = (PalLevelInfo*)g_levelInfos;
    PalLevelInfo* end = level + LEVEL_INFO_COUNT;
    for (;;) {
        if (id != level->id) {
            level++;
            if (level < end) {
                continue;
            }
            return 0;
        }
        return level;
    }
}
