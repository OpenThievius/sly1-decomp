// SPDX-License-Identifier: CC0-1.0
// The levels the game goes to by a file key of their own: the hideout and the front end. The European version has a
// copy of each for every language.
#ifndef LEVEL_KEYS_H
#define LEVEL_KEYS_H

#include "common.h"
#include "functions/game_progress.h"
#include "functions/global_tables.h"

inline const DiscFileKey* GetHideoutLevelKey()
{
#ifdef VERSION_EU
    return &g_hideoutLevelKey[g_languageIndex];
#else
    return &g_hideoutLevelKey;
#endif
}

inline const DiscFileKey* GetFrontEndLevelKey()
{
#ifdef VERSION_EU
    return &g_frontEndLevelKey[g_languageIndex];
#else
    return &g_frontEndLevelKey;
#endif
}

#endif
