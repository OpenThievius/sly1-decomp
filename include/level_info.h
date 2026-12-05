// SPDX-License-Identifier: CC0-1.0
// A level of the game: an entry of g_levelInfos (g_levelInfos; global_tables.cpp defines its 46
// entries, stride 0x2C). Each holds the key of the level's world file, the level's id
// ((episode << 8) | its number in the episode, the indexes of its records in the saved game,
// include/game_progress.h), its name and the LevelFlag bits for what it has: a key, a vault, a
// Master Thief Sprint. Written for this project from what retail's code does. PAL's table differs
// (FindLevelInfoByAnyKey).
#ifndef LEVEL_INFO_H
#define LEVEL_INFO_H

#include "identity_key.h"

struct LevelInfo {
    IdentityKey key;        // 0x00: the world's key; FindLevelInfoByKey compares its words 2 and 6
    s32 id;                 // 0x20: (episode << 8) | level
    const char* name;       // 0x24: "A Stealthy Approach", ...
    union {
        u32 flags;          // 0x28: LevelFlag bits: what the level has
        s32 signedFlags;    // 0x28: the same, read signed (CountEpisodeLevelFlags)
    };
};

typedef char check_LevelInfo[sizeof(LevelInfo) == 0x2C ? 1 : -1];

// The levels of g_levelInfos.
#define LEVEL_INFO_COUNT 46

extern const LevelInfo g_levelInfos[];   // global_tables.cpp: LEVEL_INFO_COUNT entries

#endif
