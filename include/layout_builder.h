// SPDX-License-Identifier: CC0-1.0
// A text layout (text_box_layout.h) set up in one go, or a word at a time through inline forwarders
// to its setters. A header of its own: the file that writes text_box_layout.h's functions out would
// write these out too.
#ifndef LAYOUT_BUILDER_H
#define LAYOUT_BUILDER_H

#include "text_box_layout.h"

#ifdef VERSION_EU
struct PalTextLines;    // pal_text_lines.h
#endif

struct LayoutBuilder : TextBoxLayout {
    LayoutBuilder() {}

    // The rectangle, the text's color, in PAL its lines (NULL for none) and its alignments.
#ifdef VERSION_EU
    void Set(f32 x_, f32 y_, f32 w_, f32 h_, s32 colorWord, PalTextLines* textLines, s32 horizontal, s32 vertical)
    {
        TextBoxLayout::Pos(x_, y_);
        TextBoxLayout::Size(w_, h_);
        Rgba textColor;
        textColor.word = colorWord;
        TextBoxLayout::Color(&textColor);
        TextBoxLayout::SetHorizontalAlign((s32)(uptr)textLines);
        TextBoxLayout::SetVerticalAlign(horizontal);
        SetTextLayoutVerticalPlacement(this, vertical);
    }

    LayoutBuilder(f32 x_, f32 y_, f32 w_, f32 h_, s32 colorWord, PalTextLines* textLines, s32 horizontal, s32 vertical)
    {
        Set(x_, y_, w_, h_, colorWord, textLines, horizontal, vertical);
    }
#else
    void Set(f32 x_, f32 y_, f32 w_, f32 h_, s32 colorWord, s32 horizontal, s32 vertical)
    {
        TextBoxLayout::Pos(x_, y_);
        TextBoxLayout::Size(w_, h_);
        Rgba textColor;
        textColor.word = colorWord;
        TextBoxLayout::Color(&textColor);
        TextBoxLayout::SetHorizontalAlign(horizontal);
        TextBoxLayout::SetVerticalAlign(vertical);
    }

    LayoutBuilder(f32 x_, f32 y_, f32 w_, f32 h_, s32 colorWord, s32 horizontal, s32 vertical)
    {
        Set(x_, y_, w_, h_, colorWord, horizontal, vertical);
    }
#endif
    void Pos(f32 x_, f32 y_) { TextBoxLayout::Pos(x_, y_); }
    void Size(f32 w_, f32 h_) { TextBoxLayout::Size(w_, h_); }
    void Color(const Rgba* value) { TextBoxLayout::Color(value); }
    void Color(u32 word) { TextBoxLayout::Color((const Rgba*)&word); }
    void SetHorizontalAlign(s32 value) { TextBoxLayout::SetHorizontalAlign(value); }
    void SetVerticalAlign(s32 value) { TextBoxLayout::SetVerticalAlign(value); }
#ifdef VERSION_EU
    // PAL's vertical alignment, through PAL's own setter.
    void SetVerticalPlacement(s32 value) { SetTextLayoutVerticalPlacement(this, value); }
    // The text's lines, through the setter of the word US keeps the horizontal alignment in.
    void SetLines(PalTextLines* lines) { SetHorizontalAlign((s32)(uptr)lines); }
#endif
};

#endif
