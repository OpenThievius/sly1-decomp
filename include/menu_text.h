// SPDX-License-Identifier: CC0-1.0
// The menus' text, laid out and drawn the same way in both versions: PAL wraps a text into lines
// kept beside its layout (PalTextLines), US as it draws it.
#ifndef MENU_TEXT_H
#define MENU_TEXT_H

#include "layout_builder.h"
#include "text_reader.h"
#include "functions/font.h"
#ifdef VERSION_EU
#include "pal_text_reader.h"
#endif

// A layout for a text of one line, or for a box.
struct MenuLayout : LayoutBuilder {
#ifdef VERSION_EU
    MenuLayout(f32 x_, f32 y_, f32 w_, f32 h_, s32 colorWord, s32 horizontal, s32 vertical)
        : LayoutBuilder(x_, y_, w_, h_, colorWord, NULL, horizontal, vertical) {}
#else
    MenuLayout(f32 x_, f32 y_, f32 w_, f32 h_, s32 colorWord, s32 horizontal, s32 vertical)
        : LayoutBuilder(x_, y_, w_, h_, colorWord, horizontal, vertical) {}
#endif
};

inline void DrawMenuText(GameTextReader* reader, TextBoxLayout* layout, Vec4U* clip, GifWriter* writer)
{
#ifdef VERSION_EU
    DrawWrappedAlignedText(reader, layout, clip, writer);
#else
    DrawAlignedText(reader, layout, clip, writer);
#endif
}

#endif
