// SPDX-License-Identifier: CC0-1.0
#include "pal_level_info.h"
// PAL's ComputeCompletedGoals: the same rule as US's (src/main/game_progress.cpp), over PAL's level
// table, whose entries are 0xAC bytes (pal_level_info.h).

s32 ComputeCompletedGoals(void)
{
    PalLevelInfo* level = (PalLevelInfo*)g_levelInfos;
    PalLevelInfo* end = (PalLevelInfo*)g_levelInfos + 46;
    s32 goals = LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT;
    do {
        LevelRecord* record = GetLevelRecord(level->id);
        goals &= (~level->flags | record->bits);
        level++;
    } while (level < end);
    s32 notStory = ~LEVEL_FLAG_KEY;
    // Walks episodes[1..5].flags by address, as US does: a field access here changes retail's code.
    u8* episodeFlags = (u8*)&g_saveData->episodes[1].flags;
    for (s32 i = 4; i >= 0; i--) {
        if ((*(s32*)episodeFlags & EPISODE_FLAG_BOSS_BEATEN) == 0) {
            goals &= notStory;
        }
        episodeFlags += sizeof(EpisodeRecord);
    }
    return goals;
}
