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
#ifdef VERSION_EU
#include "pal_language.h"
#endif

struct LevelInfo {
#ifdef VERSION_EU
    // PAL: a key per language. FindLevelInfoByAnyKey (PAL 0x160680) compares all five, 0x20 apart,
    // with entries 0xAC apart up to +0x1EE8; the reader at PAL 0x160718 reads the id at +0xA0.
    // The shared code PAL keeps (func_0016B190, PAL 0x16B788) reads the first key's words 1 and 7.
    union {
        IdentityKey keys[PAL_LANGUAGE_COUNT];   // 0x00
        IdentityKey key;    // 0x00: the first language's key
    };
    s32 id;                 // 0xA0: (episode << 8) | level
    s32 nameId;             // 0xA4: the level's name, as a text id (GetLevelName): PAL_TEXT_LEVEL_NAMES
                            // plus the entry's index in g_levelInfos (pal_text.h)
#else
    IdentityKey key;        // 0x00: the world's key; FindLevelInfoByKey compares its words 2 and 6
    s32 id;                 // 0x20: (episode << 8) | level
    const char* name;       // 0x24: "A Stealthy Approach", ...
#endif
    union {
        u32 flags;          // 0x28 (PAL 0xA8): LevelFlag bits: what the level has
        s32 signedFlags;    // 0x28 (PAL 0xA8): the same, read signed (CountEpisodeLevelFlags)
    };
};

#ifdef VERSION_EU
typedef char check_LevelInfo[sizeof(LevelInfo) == 0xAC ? 1 : -1];
#else
typedef char check_LevelInfo[sizeof(LevelInfo) == 0x2C ? 1 : -1];
#endif

// The levels of g_levelInfos.
#define LEVEL_INFO_COUNT 46

extern const LevelInfo g_levelInfos[];   // global_tables.cpp: LEVEL_INFO_COUNT entries

#endif
