// SPDX-License-Identifier: CC0-1.0
// PAL's text reader and the line record its layout fills (src/versions/eu/main/font/). PAL reads a
// text of byte or 16-bit characters, so its reader starts with the kind and keeps US's fields
// (text_reader.h) from the cursor on 4 to 8 bytes later. Only PAL's own definitions use these
// types. Written for this project from what PAL's code does.
#ifndef PAL_TEXT_READER_H
#define PAL_TEXT_READER_H

#include "common.h"
#include "font.h"
#include "shapes.h"

// The reader (US TextReader), 0xC0 bytes: filled from a byte string (InitByteTextReader,
// func_eu_0015DC58), a 16-bit string (InitWideTextReader, func_eu_0015DCB8) or a text id
// (InitTextReaderFromTextTable, func_eu_0015DD18), then measured or drawn.
struct PalTextReader {
    s32 kind;                   // 0x00: 0 byte characters, 1 16-bit (PeekTextReaderChar)
    u8* start;                  // 0x04: the text's start
    u8* cur;                    // 0x08: the next character (RewindTextReader, AdvanceTextReader)
    Font* font;                 // 0x0C: the font the characters are drawn in
    Font* defaultFont;          // 0x10: the font the reader was given
    u8 pad14[4];
    Font inlineFont;            // 0x18: the font a `&` code copies in (ReadTextCharAnyWidth)
    s32 fontChanged;            // 0xA0: set when a code changes the font; the draw flushes then
    // The colours are plain byte records, written as words through casts: a union with a word
    // (as US's TextReader has) changes ReadTextCharAnyWidth's code.
    Rgba4 color;                // 0xA4: the colour characters are drawn in
    Rgba4 baseColor;            // 0xA8: the colour a ~RRGGBB code set
    Rgba4 defaultColor;         // 0xAC: the colour ~. and the end of a code go back to
    Rgba4 inlineFontColor;      // 0xB0: the colour an inline font draws in
    s32 plain;                  // 0xB4: nonzero, codes are read as plain characters (ReadTextCharAnyWidth)
    u8 padB8[0xC0 - 0xB8];
};

typedef char check_PalTextReader[sizeof(PalTextReader) == 0xC0 ? 1 : -1];

// A line of a laid-out text.
struct PalTextLine {
    s32 start;                  // the character index the line starts at
    f32 width;                  // its width, less its trailing spaces
};

// The line breaks of a laid-out text (BreakTextIntoLines, func_eu_0015E4A8, fills it from a reader
// and a width limit; PAL's text layout takes it in its word at 0x14, text_box_layout.h).
struct PalTextLines {
    f32 limit;                  // 0x00: the width limit it was laid out to, 0 for none
    f32 width;                  // 0x04: the widest line's width
    f32 height;                 // 0x08: the lines' height
    s32 count;                  // 0x0C: lines laid out
    PalTextLine lines[32];      // 0x10
};

typedef char check_PalTextLines[sizeof(PalTextLines) == 0x110 ? 1 : -1];   // the element's text record ends at 0x518

#endif
