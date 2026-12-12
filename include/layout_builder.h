// SPDX-License-Identifier: CC0-1.0
// A text layout (text_box_layout.h) filled through inline forwarders to its setters. Retail's
// callers form the layout's address again for each setter call, as integration does with an
// inline function's unchanged `this`; calling the setters directly keeps the address in a
// register instead. Not in text_box_layout.h: the file that writes that header's functions out
// would write these out too.
#ifndef LAYOUT_BUILDER_H
#define LAYOUT_BUILDER_H

#include "text_box_layout.h"

struct LayoutBuilder : TextBoxLayout {
    void Pos(f32 x_, f32 y_) { TextBoxLayout::Pos(x_, y_); }
    void Size(f32 w_, f32 h_) { TextBoxLayout::Size(w_, h_); }
    void Color(s32* value) { TextBoxLayout::Color(value); }
    void Color(s32 value) { TextBoxLayout::Color(&value); }
    void SetHorizontalAlign(s32 value) { TextBoxLayout::SetHorizontalAlign(value); }
    void SetVerticalAlign(s32 value) { TextBoxLayout::SetVerticalAlign(value); }
#ifdef VERSION_EU
    // PAL's vertical alignment (TextBoxLayout::verticalPlacement), through PAL's own setter.
    void SetVerticalPlacement(s32 value) { SetTextLayoutVerticalPlacement(this, value); }
    // PAL's line record, in the word at 0x14 (SetTextLayoutHorizontalAlign).
    void SetLines(PalTextLines* lines) { SetTextLayoutHorizontalAlign(this, lines); }
#endif
};

#endif
