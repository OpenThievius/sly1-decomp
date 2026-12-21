// SPDX-License-Identifier: CC0-1.0
// A text layout (text_box_layout.h) filled through inline forwarders to its setters, so callers
// form the layout's address again for each setter call. Not in text_box_layout.h: the file that
// writes that header's functions out
// would write these out too.
#ifndef LAYOUT_BUILDER_H
#define LAYOUT_BUILDER_H

#include "text_box_layout.h"

#ifdef VERSION_EU
struct PalTextLines;    // pal_text_lines.h
#endif

struct LayoutBuilder : TextBoxLayout {
    void Pos(f32 x_, f32 y_) { TextBoxLayout::Pos(x_, y_); }
    void Size(f32 w_, f32 h_) { TextBoxLayout::Size(w_, h_); }
    void Color(const Rgba* value) { TextBoxLayout::Color(value); }
    void Color(u32 word) { TextBoxLayout::Color((const Rgba*)&word); }
    void SetHorizontalAlign(s32 value) { TextBoxLayout::SetHorizontalAlign(value); }
    void SetVerticalAlign(s32 value) { TextBoxLayout::SetVerticalAlign(value); }
#ifdef VERSION_EU
    // PAL's vertical alignment (TextBoxLayout::verticalPlacement), through PAL's own setter.
    void SetVerticalPlacement(s32 value) { SetTextLayoutVerticalPlacement(this, value); }
    // PAL's line record, in the word US keeps the horizontal alignment in, through that word's setter.
    void SetLines(PalTextLines* lines) { SetHorizontalAlign((s32)(uptr)lines); }
#endif
};

#endif
