// SPDX-License-Identifier: CC0-1.0
// The text reader (font.cpp): the text, the cursor in it, the current font and the default one,
// an inline font (Font, font.h) the text's font codes change, and four colors (0xFF808080 at
// set-up). It is built on a text and a default font (its constructor); ReadTextChar reads
// the next character, acting on the codes in the text (~ color, & font, ^ scale);
// RewindTextReader, SetTextDefaultColor, SumTextWidth, MeasureTextHeight, MeasureText and DrawAlignedText
// take it as the first parameter; SetScreenElementText, UpdateCounterCaption and DrawPauseMenu keep one on
// their stacks. Written for this project from what the game's code does.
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
        s32 text;           // the string the reader was built on, RewindTextReader
        char* start;        // the text's start, as WrapTextLines backs up to it
    };
    char* cur;              // ReadTextChar
    Font* font;             // ReadTextChar, SumTextWidth, DrawAlignedText
    Font* defaultFont;      // the font the reader was built with; ReadTextChar, MeasureTextHeight, MeasureText
    Font inlineFont;        // ReadTextChar, DrawAlignedText
    s32 fontChanged;        // RewindTextReader, ReadTextChar, DrawAlignedText
    Rgba color;             // the color characters are drawn in (ReadTextChar)
    Rgba baseColor;         // the color a ~RRGGBB code set
    Rgba defaultColor;      // the color ~. and the end of a code go back to
    Rgba inlineFontColor;   // the color (with the current alpha) an inline font draws in
};

#endif
