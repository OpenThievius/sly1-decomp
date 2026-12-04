// SPDX-License-Identifier: CC0-1.0
#include "pal_level_info.h"
// PAL's ComputeCompletedGoals: the same rule as US's (src/main/game_progress.cpp), over PAL's level
// table, whose entries are 0xAC bytes (pal_level_info.h).

s32 ComputeCompletedGoals(void)
{
    PalLevelInfo* e = (PalLevelInfo*)g_levelInfos;
    PalLevelInfo* end = (PalLevelInfo*)g_levelInfos + 46;
    s32 mask = 0xE;
    do {
        s32* p = (s32*)GetLevelRecord(e->id);
        mask &= (~e->flags | *p);
        e++;
    } while (e < end);
    s32 keep = ~2;
    // Walks episodes[1..5].flags by address, as US does: a field access here changes retail's code.
    u8* episodeFlags = (u8*)&g_saveData->episodes[1].flags;
    for (s32 i = 4; i >= 0; i--) {
        if ((*(s32*)episodeFlags & EPISODE_FLAG_BOSS_BEATEN) == 0) {
            mask &= keep;
        }
        episodeFlags += sizeof(EpisodeRecord);
    }
    return mask;
}
