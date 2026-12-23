// SPDX-License-Identifier: CC0-1.0
// The text layout the font's draws read (DrawFontString, DrawAlignedText, and Font::DrawFrame,
// which takes its first four words as the rectangle): the rectangle, the text's color and
// where the text sits in the rectangle on each axis. Other files fill it through setters they call
// and never inline. With `#pragma interface`, the one file that names this header in
// `#pragma implementation` (src/game/binocucom.cpp) writes them out, after its static
// initializer; every other file refers to them by name.
//
// PAL's layout is a word longer: its text's line breaks (lines) come before the two alignments. The
// setters write the same words in both versions, so in PAL SetHorizontalAlign sets the lines and
// SetVerticalAlign the horizontal alignment, and SetTextLayoutVerticalPlacement, which only PAL has,
// the vertical one. LayoutBuilder (layout_builder.h) hides the difference.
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

// The four-word stack buffer the draws hand a layout its color in (TextBoxLayout::Color): the
// color is its first word.
struct LayoutColorBuffer {
    Rgba color;
    s32 unused[3];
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
    void SetHorizontalAlign(s32 value);
    void SetVerticalAlign(s32 value);
};

#ifdef VERSION_EU
// PAL's setter of its vertical alignment, a free function, written out like the
// methods by binocucom.cpp.
void SetTextLayoutVerticalPlacement(TextBoxLayout* self, s32 v);
#endif

#endif
