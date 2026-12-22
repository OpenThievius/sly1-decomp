// SPDX-License-Identifier: CC0-1.0
// What each level's Master Thief Sprint and commentary need (g_levelEntries, looked up by FindLevelEntry
// in commentary_best_time.cpp).
#ifndef LEVEL_ENTRY_H
#define LEVEL_ENTRY_H

#include "common.h"
#include "disc_file_key.h"

struct LevelEntry {
    s32 levelId;            // LEVEL_ID
    f32 sprintDuration;      // the sprint's time in seconds, 0 for the world's own
#ifndef VERSION_EU
    DiscFileKey commentary;   // the voice stream, for a world that names none
#endif
    const char* credits;    // who made the level, for a world that does not say
};

#ifdef VERSION_EU
typedef char check_LevelEntry[sizeof(LevelEntry) == 0xC ? 1 : -1];
#else
typedef char check_LevelEntry[sizeof(LevelEntry) == 0x2C ? 1 : -1];
#endif

#endif
