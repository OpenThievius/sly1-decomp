// SPDX-License-Identifier: CC0-1.0
// PAL's line record: the line breaks of a laid-out text, which PAL's text layout fills and every
// PAL screen element keeps after its 16-bit text (screen_element.h). A header of its own, so that
// screen_element.h can hold it in PAL's units without the text reader's headers. Written for this
// project from what PAL's code does.
#ifndef PAL_TEXT_LINES_H
#define PAL_TEXT_LINES_H

#include "common.h"

// A line of a laid-out text.
struct PalTextLine {
    s32 start;                  // the character index the line starts at
    f32 width;                  // its width, less its trailing spaces
};

// The line breaks of a laid-out text (BreakTextIntoLines, fills it from a reader
// and a width limit; PAL's text layout takes it in its word at 0x14, text_box_layout.h).
struct PalTextLines {
    f32 limit;                  // 0x00: the width limit it was laid out to, 0 for none (BreakTextIntoLines); never read
    f32 width;                  // 0x04: the widest line's width
    f32 height;                 // 0x08: the lines' height
    s32 count;                  // 0x0C: lines laid out
    PalTextLine lines[32];      // 0x10
};

typedef char check_PalTextLines[sizeof(PalTextLines) == 0x110 ? 1 : -1];   // the element's text record ends at 0x518

#endif
