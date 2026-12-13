// SPDX-License-Identifier: CC0-1.0
// The letter GetSavingIconGlyph (src/game/screen_element.cpp) picks: PAL reads the table's bytes
// unsigned. Written for this project from what the game's code does.
#ifndef GLYPH_CHAR_H
#define GLYPH_CHAR_H

#include "common.h"

#ifdef VERSION_EU
typedef u8 GlyphChar;
#else
typedef s8 GlyphChar;
#endif

#endif
