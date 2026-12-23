// SPDX-License-Identifier: CC0-1.0
// PAL's text reader (font.cpp): US's (text_reader.h) for texts of byte or 16-bit characters.
#ifndef PAL_TEXT_READER_H
#define PAL_TEXT_READER_H

#include "common.h"
#include "font.h"
#include "shapes.h"

// PalTextReader::kind: the width of the text's characters.
enum PalTextKind {
    PAL_TEXT_KIND_BYTES = 0,
    PAL_TEXT_KIND_WIDE = 1
};

// A place in a text of either kind.
union PalTextCursor {
    u8* bytes;
    u16* wide;
};

struct PalTextReader {
    // A reader of a string of bytes, of a string of 16-bit characters, or of the text of an id. A plain
    // one takes the codes in the text as ordinary characters.
    PalTextReader(u8* string, Font* font, s32 plainText = 0);
    PalTextReader(u16* string, Font* font, s32 plainText = 0);
    PalTextReader(s32 id, Font* font, s32 plainText = 0);

    s32 kind;               // a PalTextKind
    PalTextCursor start;    // the text
    PalTextCursor cur;      // the next character
    Font* font;             // the font the characters are drawn in: defaultFont or inlineFont
    Font* defaultFont;
    Font inlineFont;        // the font a code changed to, at the default font's line height
    s32 fontChanged;        // a code has changed the font since the last character drawn
    Rgba color;             // the color the characters are drawn in
    Rgba baseColor;         // the color outside inlineFont: the default one or a code's
    Rgba defaultColor;
    Rgba inlineFontColor;   // the color of inlineFont's characters
    s32 plain;
    u8 reserved[8];
};

#endif
