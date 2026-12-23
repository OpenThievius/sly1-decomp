// SPDX-License-Identifier: CC0-1.0
// A text layout (text_box_layout.h) set up in one go, or a word at a time.
#ifndef LAYOUT_BUILDER_H
#define LAYOUT_BUILDER_H

#include "text_box_layout.h"

#ifdef VERSION_EU
struct PalTextLines;    // pal_text_lines.h
#endif

struct LayoutBuilder : TextBoxLayout {
    LayoutBuilder() {}

    // The rectangle, the text's color, in PAL its lines (null for none) and its alignments.
#ifdef VERSION_EU
    void Set(f32 x_, f32 y_, f32 w_, f32 h_, s32 colorWord, PalTextLines* textLines, s32 horizontal, s32 vertical)
    {
        TextBoxLayout::Pos(x_, y_);
        TextBoxLayout::Size(w_, h_);
        Rgba textColor;
        textColor.word = colorWord;
        TextBoxLayout::Color(&textColor);
        TextBoxLayout::SetWordAfterColor((s32)(uptr)textLines);
        TextBoxLayout::SetSecondWordAfterColor(horizontal);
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
        TextBoxLayout::SetWordAfterColor(horizontal);
        TextBoxLayout::SetSecondWordAfterColor(vertical);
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
#ifdef VERSION_EU
    void SetLines(PalTextLines* lines) { TextBoxLayout::SetWordAfterColor((s32)(uptr)lines); }
    void SetHorizontalAlign(s32 value) { TextBoxLayout::SetSecondWordAfterColor(value); }
    void SetVerticalAlign(s32 value) { SetTextLayoutVerticalPlacement(this, value); }
#else
    void SetHorizontalAlign(s32 value) { TextBoxLayout::SetWordAfterColor(value); }
    void SetVerticalAlign(s32 value) { TextBoxLayout::SetSecondWordAfterColor(value); }
#endif
};

#endif
