// SPDX-License-Identifier: CC0-1.0
// Where PAL's texts break into lines (BreakTextIntoLines). A screen element keeps the lines of its
// text, so that they are found once and not at every draw.
#ifndef PAL_TEXT_LINES_H
#define PAL_TEXT_LINES_H

#include "common.h"

struct PalTextLine {
    s32 start;              // the line's first character, counted from 1; 0 for the first line
    f32 width;              // without the spaces at its end
};

// The most lines a text can have.
#define PAL_TEXT_LINE_CAPACITY 32

struct PalTextLines {
    f32 limit;              // the width the lines were broken at, 0 for none
    f32 width;              // the widest line's
    f32 height;             // of all the lines
    s32 count;
    PalTextLine lines[PAL_TEXT_LINE_CAPACITY];
};

typedef char check_PalTextLines[sizeof(PalTextLines) == 0x110 ? 1 : -1];

#endif
