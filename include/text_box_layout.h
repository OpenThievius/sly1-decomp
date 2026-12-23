// SPDX-License-Identifier: CC0-1.0
// The text layout the font's draws read (DrawFontString, DrawAlignedText, and Font::DrawFrame,
// which takes its first four words as the rectangle): the rectangle, the text's color and
// where the text sits in the rectangle on each axis. Its setters are defined in src/game/binocucom.cpp.
//
// PAL's layout is a word longer: its text's line breaks (lines) come before the two alignments. The
// setters write the same words in both versions: the two after the color are the two alignments in US, and
// the lines and the horizontal alignment in PAL, where SetTextLayoutVerticalPlacement sets the vertical one.
// LayoutBuilder (layout_builder.h) names each setter by what it sets.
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
    void SetWordAfterColor(s32 value);
    void SetSecondWordAfterColor(s32 value);
};

#ifdef VERSION_EU
// Sets PAL's vertical alignment.
void SetTextLayoutVerticalPlacement(TextBoxLayout* self, s32 v);
#endif

#endif
