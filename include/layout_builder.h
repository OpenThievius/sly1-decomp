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
        TextBoxLayout::SetLines(textLines);
        TextBoxLayout::SetHorizontalAlign(horizontal);
        TextBoxLayout::SetVerticalAlign(vertical);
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
#ifdef VERSION_EU
    void SetLines(PalTextLines* value) { TextBoxLayout::SetLines(value); }
#endif
    void SetHorizontalAlign(s32 value) { TextBoxLayout::SetHorizontalAlign(value); }
    void SetVerticalAlign(s32 value) { TextBoxLayout::SetVerticalAlign(value); }
};

// Sets a layout up for a text of one line or for a box, aligned to its top, and to its left by default, and returns it.
inline TextBoxLayout* SetPlacedLayout(LayoutBuilder* layout, f32 x, f32 y, f32 w, f32 h, s32 colorWord,
                                      s32 horizontal = TEXT_ALIGN_START)
{
    layout->Pos(x, y);
    layout->Size(w, h);
    ConstructedRgba color = colorWord;
    layout->Color(&color);
#ifdef VERSION_EU
    layout->SetLines(NULL);
#endif
    layout->SetHorizontalAlign(horizontal);
    layout->SetVerticalAlign(TEXT_ALIGN_START);
    return layout;
}

#endif
