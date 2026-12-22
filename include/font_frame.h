// SPDX-License-Identifier: CC0-1.0
// The style of a text frame: the box a menu, caption or HUD element draws behind its text
// (Font::DrawFrame), cut from a glyph of a font.
#ifndef FONT_FRAME_H
#define FONT_FRAME_H

#include "common.h"
#include "packet_writer.h"
#include "shapes.h"
#include "functions/memory_set.h"

struct Font;

// The frames' color: blue 0x4B, green 0x7D, opaque.
#define FRAME_STYLE_COLOR 0xFF7D4B00

struct FrameStyle {
    Font* font;
#ifdef VERSION_EU
    u8 glyph;
#else
    s8 glyph;               // the glyph the box is cut from (FrameBox)
#endif
    f32 paddingX;           // the space left around the text, in units of the font
    f32 paddingY;
    f32 scaleX;             // the size the box's corners are drawn at
    f32 scaleY;
    Rgba color;
};

// The two boxes the counters' font has a glyph for: a bright outline around a dark middle ('-') and a
// dark shade with soft edges ('=').
enum FrameBox {
    FRAME_BOX_OUTLINED = 0,
    FRAME_BOX_SHADED = 1
};

// Builds a style but for its font, which the element that takes the style as its frame sets.
inline void BuildFrameStyle(FrameStyle* style, FrameBox box, s32 paddingX, s32 paddingY, f32 scale)
{
    FillMemory(style, 0, sizeof(FrameStyle));
    style->glyph = box == FRAME_BOX_SHADED ? '=' : '-';
    style->paddingX = paddingX;
    style->paddingY = paddingY;
    style->scaleY = style->scaleX = scale;
    style->color.word = FRAME_STYLE_COLOR;
}

// A style built by its file's static initializer.
struct BuiltFrameStyle : FrameStyle {
    BuiltFrameStyle(FrameBox box, s32 paddingX_, f32 scale)
    {
        FillMemory(this, 0, sizeof(FrameStyle));
        glyph = box == FRAME_BOX_SHADED ? '=' : '-';
        paddingX = paddingX_;
        scaleY = scaleX = scale;
        color.word = FRAME_STYLE_COLOR;
    }
    BuiltFrameStyle(FrameBox box, s32 paddingX_, s32 paddingY_, f32 scale)
    {
        BuildFrameStyle(this, box, paddingX_, paddingY_, scale);
    }
};

#endif
