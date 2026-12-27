// SPDX-License-Identifier: CC0-1.0
// The level being played, as the saved game names it.
#ifndef CURRENT_LEVEL_H
#define CURRENT_LEVEL_H

#include "common.h"
#include "game_progress.h"
#include "functions/game_progress.h"

// Returns the LevelId of the level being played.
inline s32 GetCurrentLevelId()
{
    return LEVEL_ID(g_saveData->episodeIndex, g_saveData->levelIndex);
}

#endif
