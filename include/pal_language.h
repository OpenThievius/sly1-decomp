// SPDX-License-Identifier: CC0-1.0
// The languages PAL plays in: the ones its menus offer and the one being played. Only PAL's own
// definitions use it. Written for this project from what PAL's code does.
#ifndef PAL_LANGUAGE_H
#define PAL_LANGUAGE_H

#include "common.h"

// The languages PAL plays in: a level has a world key for each.
#define PAL_LANGUAGE_COUNT 5

extern s32 g_languageIds[PAL_LANGUAGE_COUNT];  // the game's language id of each language offered
extern s32 g_languageCount;     // how many languages are offered
extern s32 g_languageIndex;     // the language being played: its index in g_languageIds

#endif
