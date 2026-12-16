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

// PalTextReader::kind: the width of the text's characters.
enum PalTextKind {
    PAL_TEXT_KIND_BYTES = 0,    // byte characters
    PAL_TEXT_KIND_WIDE = 1,     // 16-bit characters
};

// The reader (US TextReader), 0xC0 bytes: built on a byte string (InitByteTextReader), a 16-bit
// string (InitWideTextReader) or a text id (InitTextReaderFromTextTable), then measured or drawn.
struct PalTextReader {
    // Each sets the reader up with the default font, every color at the starting color and
    // the plain flag, and rewinds it: on a string of bytes (PAL_TEXT_KIND_BYTES), of 16-bit characters
    // (PAL_TEXT_KIND_WIDE), or on the text of an id (GetTextTableEntry, PAL_TEXT_KIND_WIDE).
    PalTextReader(u8* string, Font* font, s32 plainText);
    PalTextReader(u16* string, Font* font, s32 plainText);
    PalTextReader(s32 id, Font* font, s32 plainText);

    s32 kind;                   // a PalTextKind (PeekTextReaderChar)
    u8* start;                  // the text's start
    u8* cur;                    // the next character (RewindTextReader, AdvanceTextReader)
    Font* font;                 // the font the characters are drawn in
    Font* defaultFont;          // the font the reader was given
    Font inlineFont;            // the font a `&` code copies in (ReadTextCharAnyWidth)
    s32 fontChanged;            // set when a code changes the font; the draw flushes then
    Rgba color;                 // the color characters are drawn in
    Rgba baseColor;             // the color a ~RRGGBB code set
    Rgba defaultColor;          // the color ~. and the end of a code go back to
    Rgba inlineFontColor;       // the color an inline font draws in
    s32 plain;                  // nonzero, codes are read as plain characters (ReadTextCharAnyWidth)
    u8 reserved[8];             // the reader's last two words, which nothing reads or writes
};

#endif
