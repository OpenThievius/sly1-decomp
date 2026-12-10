// SPDX-License-Identifier: CC0-1.0
#include "pal_level_info.h"
// PAL's ComputeCompletedGoals: the same rule as US's (src/game/game_progress.cpp), over PAL's level
// table, whose entries are 0xAC bytes (pal_level_info.h).

s32 ComputeCompletedGoals(void)
{
    PalLevelInfo* level = (PalLevelInfo*)g_levelInfos;
    PalLevelInfo* end = (PalLevelInfo*)g_levelInfos + LEVEL_INFO_COUNT;
    s32 goals = LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT;
    do {
        LevelRecord* record = GetLevelRecord(level->id);
        goals &= (~level->flags | record->bits);
        level++;
    } while (level < end);
    s32 notStory = ~LEVEL_FLAG_KEY;
    // The flags of episodes 1 to 5 (the five with a boss), one record apart.
    u8* episodeFlags = (u8*)&g_saveData->episodes[1].flags;
    for (s32 i = 4; i >= 0; i--) {
        if ((*(s32*)episodeFlags & EPISODE_FLAG_BOSS_BEATEN) == 0) {
            goals &= notStory;
        }
        episodeFlags += sizeof(EpisodeRecord);
    }
    return goals;
}
