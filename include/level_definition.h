// SPDX-License-Identifier: CC0-1.0
// The definition of a level of the game (g_levelDefinitions): its world file, its id, its name and its
// goals.
#ifndef LEVEL_DEFINITION_H
#define LEVEL_DEFINITION_H

#include "disc_file_key.h"
#ifdef VERSION_EU
#include "pal_language.h"
#endif

struct LevelDefinition {
#ifdef VERSION_EU
    DiscFileKey keys[PAL_LANGUAGE_COUNT]; // the world's file in each language
    s32 id;                 // LevelId
    s32 nameId;             // the name's text id (pal_text.h)
#else
    DiscFileKey key;        // the world's file
    s32 id;                 // LevelId
    const char* name;
#endif
    s32 goalFlags;          // LevelFlag bits: what there is to do in the level
};

#ifdef VERSION_EU
typedef char check_LevelDefinition[sizeof(LevelDefinition) == 0xAC ? 1 : -1];
#else
typedef char check_LevelDefinition[sizeof(LevelDefinition) == 0x2C ? 1 : -1];
#endif

#define LEVEL_COUNT 46

#endif
