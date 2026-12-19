// SPDX-License-Identifier: CC0-1.0
// The style of a text frame.
#ifndef FONT_FRAME_H
#define FONT_FRAME_H

#include "common.h"
#include "packet_writer.h"
#include "shapes.h"
#include "functions/memory_set.h"

// The style of a text frame, the box a menu, caption or HUD element draws around its text: the
// font that draws it (a screen element keeps a pointer to the style as its frame and calls the
// font's DrawFrame with it and the text layout), the font glyph the box is cut from
// ('-' or '='), the padding the box leaves around the layout's rectangle (in font units), the font
// scale it is drawn at and its color.
struct Font;

// The frames' orange: blue 0x4B, green 0x7D, opaque.
#define FRAME_STYLE_COLOR 0xFF7D4B00

struct FrameStyle {
    Font* font;
#ifdef VERSION_EU
    u8 glyph;               // the same, read unsigned in PAL's build (Font::DrawFrame)
#else
    s8 glyph;               // the character of the font glyph the box is cut from
#endif
    f32 paddingX;
    f32 paddingY;
    f32 scaleX;
    f32 scaleY;
    Rgba color;
};

// The two glyphs a frame is cut from, '-' and '=' [inference: the box's edges in one line or two].
enum FrameLine {
    FRAME_LINE_SINGLE = 0,
    FRAME_LINE_DOUBLE = 1
};

// A frame style built by its file's static initializer: cleared, then given its glyph, padding,
// scale and the frames' orange color; the element that installs it as its frame sets the font.
// The screen elements' styles are FrameStyle itself, built by a function written out with the
// same stores (ConstructScreenTextStyles) until their file's static initializer is written with
// these constructors. The paddings are integers converted where they are stored, and the glyph is
// chosen from the kind of line.
struct BuiltFrameStyle : FrameStyle {
    BuiltFrameStyle(FrameLine line, s32 paddingX_, f32 scale)
    {
        FillMemory(this, 0, sizeof(FrameStyle));
        glyph = line == FRAME_LINE_DOUBLE ? '=' : '-';
        paddingX = paddingX_;
        scaleY = scaleX = scale;
        color.word = FRAME_STYLE_COLOR;
    }
    BuiltFrameStyle(FrameLine line, s32 paddingX_, s32 paddingY_, f32 scale)
    {
        FillMemory(this, 0, sizeof(FrameStyle));
        glyph = line == FRAME_LINE_DOUBLE ? '=' : '-';
        paddingX = paddingX_;
        paddingY = paddingY_;
        scaleY = scaleX = scale;
        color.word = FRAME_STYLE_COLOR;
    }
};

#endif
