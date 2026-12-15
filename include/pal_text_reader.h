// SPDX-License-Identifier: CC0-1.0
// PAL's text reader (src/game/font.cpp, under VERSION_EU), with the line record its layout fills in
// pal_text_lines.h. PAL reads a text of byte or 16-bit characters, so its reader starts with the
// kind and keeps US's fields (text_reader.h) from the cursor on 4 to 8 bytes later. Only PAL's own
// definitions use these types. Written for this project from what PAL's code does.
#ifndef PAL_TEXT_READER_H
#define PAL_TEXT_READER_H

#include "common.h"
#include "font.h"
#include "shapes.h"

// The reader (US TextReader), 0xC0 bytes: built on a byte string (InitByteTextReader), a 16-bit
// string (InitWideTextReader) or a text id (InitTextReaderFromTextTable), then measured or drawn.
struct PalTextReader {
    // Each sets the reader up with the default font, every color at the starting color and
    // the plain flag, and rewinds it: on a string of bytes (kind 0), of 16-bit characters (kind
    // 1), or on the text of an id (GetTextTableEntry, kind 1).
    PalTextReader(u8* string, Font* font, s32 plainText);
    PalTextReader(u16* string, Font* font, s32 plainText);
    PalTextReader(s32 id, Font* font, s32 plainText);

    s32 kind;                   // 0x00: 0 byte characters, 1 16-bit (PeekTextReaderChar)
    u8* start;                  // 0x04: the text's start
    u8* cur;                    // 0x08: the next character (RewindTextReader, AdvanceTextReader)
    Font* font;                 // 0x0C: the font the characters are drawn in
    Font* defaultFont;          // 0x10: the font the reader was given
    Font inlineFont;            // 0x18: the font a `&` code copies in (ReadTextCharAnyWidth)
    s32 fontChanged;            // 0xA0: set when a code changes the font; the draw flushes then
    // The colors are byte records, read and written as whole words.
    Rgba4 color;                // 0xA4: the color characters are drawn in
    Rgba4 baseColor;            // 0xA8: the color a ~RRGGBB code set
    Rgba4 defaultColor;         // 0xAC: the color ~. and the end of a code go back to
    Rgba4 inlineFontColor;      // 0xB0: the color an inline font draws in
    s32 plain;                  // 0xB4: nonzero, codes are read as plain characters (ReadTextCharAnyWidth)
    u8 reserved[8];             // 0xB8: the reader's last two words, which nothing reads or writes
};

#endif
