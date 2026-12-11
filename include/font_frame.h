// SPDX-License-Identifier: CC0-1.0
// The font upload frame, and the style of a text frame.
#ifndef FONT_FRAME_H
#define FONT_FRAME_H

#include "common.h"
#include "packet_writer.h"

extern "C" void* FillMemory(void* p, s32 value, s32 size);

struct FontUploadFrame { PacketWriter a; u8 buf[0x100]; };

// The style of a text frame, the box a menu, caption or HUD element draws around its text: the
// font that draws it (a screen element keeps a pointer to the style as its frame and calls the
// font's DrawFrame with it and the text layout), the font glyph the box is cut from
// ('-' or '='), the padding the box leaves around the layout's rectangle (in font units), the font
// scale it is drawn at and its color.
struct FrameStyle {
    Font* font;             // 0x00
#ifdef VERSION_EU
    u8 glyph;               // 0x04: the same, read unsigned in PAL's build (Font::DrawFrame)
#else
    s8 glyph;               // 0x04: the character of the font glyph the box is cut from
#endif
    u8 pad5[3];
    f32 paddingX;           // 0x08
    f32 paddingY;           // 0x0C
    f32 scaleX;             // 0x10
    f32 scaleY;             // 0x14
    u32 color;              // 0x18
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
// chosen from the kind of line: retail loads both after the clear, where a float or a character
// passed in would be held across the call.
struct BuiltFrameStyle : FrameStyle {
    BuiltFrameStyle(FrameLine line, s32 paddingX_, f32 scale)
    {
        FillMemory(this, 0, sizeof(FrameStyle));
        glyph = line == FRAME_LINE_DOUBLE ? '=' : '-';
        paddingX = paddingX_;
        scaleY = scaleX = scale;
        color = 0xFF7D4B00;
    }
    BuiltFrameStyle(FrameLine line, s32 paddingX_, s32 paddingY_, f32 scale)
    {
        FillMemory(this, 0, sizeof(FrameStyle));
        glyph = line == FRAME_LINE_DOUBLE ? '=' : '-';
        paddingX = paddingX_;
        paddingY = paddingY_;
        scaleY = scaleX = scale;
        color = 0xFF7D4B00;
    }
};

#endif
