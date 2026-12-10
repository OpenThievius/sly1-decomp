// SPDX-License-Identifier: CC0-1.0
#include "pal_level_info.h"
// Counts the levels of an episode that have a treasure key, a vault and a Master Thief Sprint,
// over PAL's 0xAC-byte level entries (pal_level_info.h).

void CountEpisodeLevelFlags(s32 episode, s32* keys, s32* vaults, s32* sprints)
{
    *sprints = 0;
    *vaults = 0;
    *keys = 0;
    PalLevelInfo* level = (PalLevelInfo*)g_levelInfos;
    PalLevelInfo* end = level + LEVEL_INFO_COUNT;
    do {
        if ((level->id >> 8) == episode) {
            if (level->flags & LEVEL_FLAG_KEY) {
                *keys += 1;
            }
            if (level->flags & LEVEL_FLAG_VAULT) {
                *vaults += 1;
            }
            if (level->flags & LEVEL_FLAG_SPRINT) {
                *sprints += 1;
            }
        }
        level++;
    } while (level < end);
}
