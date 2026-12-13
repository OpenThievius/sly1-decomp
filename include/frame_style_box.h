// SPDX-License-Identifier: CC0-1.0
// A frame style's box (font_frame.h) drawn around a text layout through the style's font, when the
// style has one: the menus, captions and screen elements draw their boxes so.
#ifndef FRAME_STYLE_BOX_H
#define FRAME_STYLE_BOX_H

#include "common.h"
#include "font.h"
#include "font_frame.h"

struct FrameStyleBox {
    static void Draw(FrameStyle* style, TextBoxLayout* layout, PacketWriter* writer)
    {
        Font* font = style->font;
        if (font != NULL) {
            font->DrawFrame(style, layout, writer);
        }
    }
};

#endif
