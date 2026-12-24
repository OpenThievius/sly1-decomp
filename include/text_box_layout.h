// SPDX-License-Identifier: CC0-1.0
// The text layout the font's draws read (DrawFontString, DrawAlignedText, and Font::DrawFrame,
// which takes its first four words as the rectangle): the rectangle, the text's color and
// where the text sits in the rectangle on each axis. Its setters are defined in src/game/binocucom.cpp.
//
// PAL's layout is a word longer: its text's line breaks (lines) come before the two alignments.
#ifndef TEXT_BOX_LAYOUT_H
#define TEXT_BOX_LAYOUT_H

#pragma interface

#include "shapes.h"

struct PalTextLines;    // pal_text_lines.h

// Where the text sits in the layout's rectangle on one axis (DrawFontString, DrawAlignedText):
// against the left or top edge, centered (any value but these two centers), or against the right
// or bottom edge.
enum TextAlign {
    TEXT_ALIGN_START = 0,
    TEXT_ALIGN_CENTER = 1,
    TEXT_ALIGN_END = 2
};

struct TextBoxLayout {
    f32 x, y;
    f32 w, h;
    Rgba color;
#ifdef VERSION_EU
    PalTextLines* lines;    // the text's line breaks (BreakTextIntoLines), null for one line of the whole text
#endif
    s32 horizontalAlign;    // a TextAlign
    s32 verticalAlign;      // a TextAlign

    void Pos(f32 x_, f32 y_);
    void Size(f32 w_, f32 h_);
    void Color(const Rgba* value);
#ifdef VERSION_EU
    void SetLines(PalTextLines* value);
#endif
    void SetHorizontalAlign(s32 value);
    void SetVerticalAlign(s32 value);
};

// Sets where the text sits in the rectangle on both axes (TextAlign).
static inline void AlignText(TextBoxLayout* layout, s32 horizontal, s32 vertical)
{
    layout->horizontalAlign = horizontal;
    layout->verticalAlign = vertical;
}

#endif
