// SPDX-License-Identifier: CC0-1.0
// A character of a byte string as the text functions read it: PAL reads the bytes unsigned, for the
// accented letters above 0x7F.
#ifndef GLYPH_CHAR_H
#define GLYPH_CHAR_H

#include "common.h"

#ifdef VERSION_EU
typedef u8 GlyphChar;
#else
typedef s8 GlyphChar;
#endif

#endif
