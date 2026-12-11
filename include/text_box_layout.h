// SPDX-License-Identifier: CC0-1.0
// The text layout the font's draws read (DrawFontString, DrawAlignedText, and a frame style's
// drawBox, which takes its first four words as the rectangle): the rectangle, the text's color and
// where the text sits in the rectangle on each axis. Other files fill it through setters they call
// and never inline. With `#pragma interface`, the one file that names this header in
// `#pragma implementation` (src/game/binocucom.cpp) writes them out, after its static
// initializer; every other file refers to them by name.
//
// PAL's layout is a word longer: the word at 0x14 holds a record of the text's lines (its
// func_eu_0015E7E0 reads it), and the two alignments move to 0x18 and 0x1C. The setters here are
// the same bytes in both versions, so in PAL SetHorizontalAlign writes the line record and
// SetVerticalAlign the horizontal alignment; PAL's own SetTextLayoutVerticalPlacement
// (func_eu_001374E0) writes the vertical one, the word PAL adds (verticalPlacement). PAL's code
// says so where it uses them.
#ifndef TEXT_BOX_LAYOUT_H
#define TEXT_BOX_LAYOUT_H

#pragma interface

struct __attribute__((packed)) LayoutRgba { u32 value; };

// Where the text sits in the layout's rectangle on one axis (DrawFontString, DrawAlignedText):
// against the left or top edge, centered (any value but these two centers), or against the right
// or bottom edge.
enum TextAlign {
    TEXT_ALIGN_START = 0,
    TEXT_ALIGN_CENTER = 1,
    TEXT_ALIGN_END = 2
};

struct TextBoxLayout {
    f32 x, y;               // 0x00
    f32 w, h;               // 0x08
    LayoutRgba color;       // 0x10
    s32 horizontalAlign;    // 0x14: a TextAlign
    s32 verticalAlign;      // 0x18: a TextAlign
#ifdef VERSION_EU
    s32 verticalPlacement;  // PAL 0x1C: PAL's vertical alignment (SetTextLayoutVerticalPlacement); the two
                            // words before it hold PAL's line record and its horizontal alignment
#endif

    void Pos(f32 x_, f32 y_);
    void Size(f32 w_, f32 h_);
    void Color(s32* value);
    void SetHorizontalAlign(s32 value);
    void SetVerticalAlign(s32 value);
};

#ifdef VERSION_EU
// PAL's setter of its vertical alignment (verticalPlacement), a free function, written out like the
// methods by binocucom.cpp.
void SetTextLayoutVerticalPlacement(TextBoxLayout* self, s32 v);
#endif

#endif
