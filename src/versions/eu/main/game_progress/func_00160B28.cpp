// SPDX-License-Identifier: CC0-1.0
// The completion percentage shown on the pause screen (ComputeCompletionPercent in
// game_progress.cpp). PAL: each entry of the level table is a PalLevelInfo (0xAC bytes, a key per
// language), not a LevelInfo.
#include "pal_level_info.h"

s32 ComputeCompletionPercent(GameProgress* progress)
{
    u8* save = (u8*)progress;
    s32 total = 0;
    s32 done = 0;
    u32 levelIndex;
    s32 boss;
    // A point per level outside episode 0 for its visit, and one per goal it has that is done.
    for (levelIndex = 0; levelIndex < COMPLETION_LEVEL_COUNT; levelIndex++) {
        PalLevelInfo* level = (PalLevelInfo*)g_levelInfos + levelIndex;
        u32 id = level->id;
        s32 episode = (s32)id >> 8;
        if (episode != 0) {
            u32 has = level->flags;
            u32* record = &progress->episodes[episode].levels[id & 0xFF].bits;
            u32 goal;
            total++;
            done += *record & LEVEL_FLAG_VISITED;
            for (goal = LEVEL_FLAG_KEY; goal & (LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT); goal <<= 1) {
                if (has & goal) {
                    total++;
                    if (*record & goal) done++;
                }
            }
        }
    }
    // A point per boss beaten.
    for (boss = 0; boss < COMPLETION_BOSS_COUNT; boss++) {
        total++;
        // episodes[boss + 1].flags by address, as in the US function
        if (*(u32*)(save + 0x8A4 + boss * 0x44C) & EPISODE_FLAG_BOSS_BEATEN) done++;
    }
    if (done == 0) return 0;
    if (done == total) return 100;
    return PercentClampS32::Of(done * 100 / total, 1, 99);
}
