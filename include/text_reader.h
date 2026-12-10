// SPDX-License-Identifier: CC0-1.0
// The text reader (font.cpp): the text, the cursor in it, the current font and the default one,
// an inline font (Font, font.h) the text's font codes change, and four colors (0xFF808080 at
// set-up). It is built on a text and a default font (its constructor); ReadTextChar reads
// the next character, acting on the codes in the text (~ color, & font, ^ scale);
// RewindTextReader, SetTextDefaultColor, SumTextWidth, MeasureTextHeight, MeasureText and DrawAlignedText
// take it as the first parameter; SetScreenElementText, UpdateCounterCaption and DrawPauseMenu keep one on
// their stacks. Written for this project from what retail's code does
// (matching/build/swarm/st3/groups.tsv, g1818 and g1822).
//
// No code shows its size: the callers' frames give it 0xB0 bytes, which is what its fields
// come to (Font is 0x88 bytes).
#ifndef TEXT_READER_H
#define TEXT_READER_H

#include "common.h"
#include "shapes.h"
#include "font.h"

struct TextReader {
    // Sets the reader up on the string with the default font, every color at the starting
    // color, and rewinds it.
    TextReader(char* string, Font* font);

    union {
        s32 text;           // 0x00: the string the reader was built on, RewindTextReader
        u32 u00;            // 0x00
        char* start;        // 0x00: the text's start, as WrapTextLines backs up to it
    };
    char* cur;              // 0x04: ReadTextChar
    Font* font;             // 0x08: ReadTextChar, SumTextWidth, DrawAlignedText
    Font* defaultFont;      // 0x0C: the font the reader was built with; ReadTextChar, MeasureTextHeight, MeasureText
    Font inlineFont;        // 0x10: ReadTextChar, DrawAlignedText
    s32 fontChanged;        // 0x98: RewindTextReader, ReadTextChar, DrawAlignedText
    union {
        u32 colorBits;      // 0x9C: the color characters are drawn in (ReadTextChar)
        Rgba4 color;        // 0x9C
    };
    union {
        u32 baseColorBits;  // 0xA0: the color a ~RRGGBB code set
        Rgba4 baseColor;    // 0xA0
    };
    union {
        u32 defaultColorBits; // 0xA4: the color ~. and the end of a code go back to
        Rgba4 defaultColor; // 0xA4
    };
    union {
        u32 inlineFontColorBits; // 0xA8: the color (with the current alpha) an inline font draws in
        Rgba4 inlineFontColor; // 0xA8
    };
};

#endif
