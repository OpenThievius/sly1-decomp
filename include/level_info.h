// SPDX-License-Identifier: CC0-1.0
// A level of the game: an entry of g_levelInfos (global_tables.cpp defines its 46
// entries, stride 0x2C). Each holds the key of the level's world file, the level's id
// ((episode << 8) | its number in the episode, the indexes of its records in the saved game,
// include/game_progress.h), its name and the LevelFlag bits for what it has: a key, a vault, a
// Master Thief Sprint. Written for this project from what the game's code does. PAL's table differs
// (FindLevelInfoByAnyKey).
#ifndef LEVEL_INFO_H
#define LEVEL_INFO_H

#include "identity_key.h"
#ifdef VERSION_EU
#include "pal_language.h"
#endif

struct LevelInfo {
#ifdef VERSION_EU
    // PAL: a key per language. FindLevelInfoByAnyKey compares all five, 0x20 apart,
    // with entries 0xAC apart up to +0x1EE8; another reader reads the id at +0xA0.
    // The shared code PAL keeps (ConfirmHideoutChoice) reads the first key's words 1 and 7.
    union {
        IdentityKey keys[PAL_LANGUAGE_COUNT];
        IdentityKey key;    // the first language's key
    };
    s32 id;                 // (episode << 8) | level
    s32 nameId;             // the level's name, as a text id (GetLevelName): PAL_TEXT_LEVEL_NAMES
                            // plus the entry's index in g_levelInfos (pal_text.h)
#else
    IdentityKey key;        // the world's key; FindLevelInfoByKey compares its words 2 and 6
    s32 id;                 // (episode << 8) | level
    const char* name;       // "A Stealthy Approach", ...
#endif
    union {
        u32 flags;          // LevelFlag bits: what the level has
        s32 signedFlags;    // the same, read signed (CountEpisodeLevelFlags)
    };
};

#ifdef VERSION_EU
typedef char check_LevelInfo[sizeof(LevelInfo) == 0xAC ? 1 : -1];
#else
typedef char check_LevelInfo[sizeof(LevelInfo) == 0x2C ? 1 : -1];
#endif

// The levels of g_levelInfos.
#define LEVEL_INFO_COUNT 46

#endif
