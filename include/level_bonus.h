// SPDX-License-Identifier: CC0-1.0
// What each level's Master Thief Sprint and commentary need (g_levelBonuses, looked up by FindLevelBonus
// in sprint_commentary.cpp).
#ifndef LEVEL_BONUS_H
#define LEVEL_BONUS_H

#include "common.h"
#include "disc_file_key.h"

struct LevelBonus {
    s32 levelId;            // LEVEL_ID
    f32 sprintDuration;     // the sprint's time in seconds, 0 for the world's own
#ifndef VERSION_EU
    DiscFileKey commentary; // the voice stream, for a world that names none
#endif
    const char* credits;    // who made the level, for a world that does not say
};

#define LEVEL_BONUS_COUNT 33

#ifdef VERSION_EU
typedef char check_LevelBonus[sizeof(LevelBonus) == 0xC ? 1 : -1];
#else
typedef char check_LevelBonus[sizeof(LevelBonus) == 0x2C ? 1 : -1];
#endif

#endif
