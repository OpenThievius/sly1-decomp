// SPDX-License-Identifier: CC0-1.0
// A character of the game's own texts (captions, labels, the screen elements' lines): PAL's are 16 bits wide.
#ifndef GAME_CHAR_H
#define GAME_CHAR_H

#include "common.h"

#ifdef VERSION_EU
typedef u16 GameChar;
#else
typedef char GameChar;
#endif

#endif
