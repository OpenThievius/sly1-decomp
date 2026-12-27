// SPDX-License-Identifier: CC0-1.0
// The fonts: images that hold the glyphs side by side, a table of where each glyph is, and the
// methods text is measured and drawn with (font.cpp). FontBase has what a font needs whatever its
// glyphs come from; Font, with its images and glyph table, is the only kind the game has.
#ifndef FONT_H
#define FONT_H

#include "common.h"

struct Font;

// The fonts by id. A text changes font with '&' and the font's key (g_fontEscapeKeys).
enum FontId {
    FONT_ID_NONE = -1,
    FONT_ID_DEFAULT = 0,        // the text's font ("&0")
    FONT_ID_BUTTON_ICONS = 1,   // the controller's buttons and sticks, and the saving icon ("&2")
    FONT_ID_COUNTER = 2,        // the counters' digits and icons, and the frames' boxes ("&1")
    FONT_ID_EPISODE_ICONS = 3,  // the episode's own coin, treasure key and vault ("&3")
    FONT_ID_LEVEL_ICONS = 4     // the level's own icons: a minigame's, a boss's faces, the movies' pictures ("&4")
};

// The number of fonts a world can have, one of each id.
#define FONT_SLOT_COUNT 5

// An image of the level's data: its size, format and pixels, and the GS register that selects it.
struct ImageRecord {
    u16 width;
    u16 height;
    u32 flags;
    u8 pixelFormat;
    u8 bufferWidth;
    u16 bumpSize;           // the video memory it takes
    u32 bytes;
    union {
        s32 dataOffset;     // as stored: where the pixels are in the level's image data
        u8* data;           // once loaded: the pixels
    };
    s32 blockCount;         // the pixels' size in 16-byte blocks
    u64 texWord;            // its TEX0 register
};
typedef char check_ImageRecord[sizeof(ImageRecord) == 0x20 ? 1 : -1];

// A palette of the level's data.
struct PaletteRecord {
    u32 flags;
    u16 colorCount;
    u16 bumpSize;           // the video memory it takes
    union {
        s32 dataOffset;     // as stored: where the colors are in the level's image data
        u8* data;           // once loaded: the colors
    };
    s32 blockCount;         // the colors' size in 16-byte blocks
    u64 texWord;            // the palette's part of a TEX0 register
};
typedef char check_PaletteRecord[sizeof(PaletteRecord) == 0x18 ? 1 : -1];

// A character to look up in a font.
#ifdef VERSION_EU
typedef u16 GlyphKey;
#else
typedef s8 GlyphKey;
#endif

// A glyph: its character, and its place in the font's image in texels.
struct FontGlyph {
    u16 key;
    u16 u;
    u16 v;
    u16 w;
};
typedef char check_FontGlyph[sizeof(FontGlyph) == 8 ? 1 : -1];

struct FontScale {
    f32 x;
    f32 y;
};

// The scales a font can have pushed at once.
#define FONT_SCALE_STACK_CAPACITY 4

struct Vec4U;
class GifWriter;
struct FrameStyle;
struct TextBoxLayout;

// The metrics of a font and the methods text is measured and drawn with.
struct FontBase {
    s32 emWidth;            // the widest letter's width
    s32 spaceWidth;         // the width of a space, and of any other character without a glyph
    s32 height;             // a line's height; like the widths, in texels
    s32 depth;              // the scales pushed (PushFontScale)
    FontScale stack[FONT_SCALE_STACK_CAPACITY];
    s32 useTestWord;        // draw with testWord in place of the usual pixel tests
    u64 testWord;           // a GS TEST register
    s32 drawZ;              // the depth the glyphs are drawn at
    f32 sx;                 // the scale
    f32 sy;

    // Makes a copy of the font, its scale multiplied by scaleX and scaleY.
    virtual Font* Clone(f32 scaleX, f32 scaleY) = 0;
    // Whether the font has a glyph for a character.
    virtual s32 Has(s32 c) = 0;
    // The width a character takes up in a line.
    virtual f32 Width(s32 c) = 0;
    // Begins a text: sets the clip rectangle, if there is one, and the state the glyphs are drawn with.
    virtual void Begin(Vec4U* clip, GifWriter* writer);
    // Goes on with a text that has changed to this font.
    virtual void Flush(GifWriter* writer) = 0;
    // Draws a character with its top left corner at (x, y) and returns its width.
    virtual f32 Draw(f32 x, f32 y, s32 c, u32 color, GifWriter* writer) = 0;
    // Ends a text: lifts the clip rectangle, if there was one.
    virtual void End(Vec4U* clip, GifWriter* writer);
    // Draws a character turned a quarter turn, as a text of its own.
    virtual void DrawTurned(f32 x, f32 y, s32 c, u32 color, GifWriter* writer) = 0;
    // Draws a frame around a layout's rectangle.
    virtual void DrawFrame(FrameStyle* style, TextBoxLayout* layout, GifWriter* writer) = 0;
};

// A font with its images and glyph table.
struct Font : FontBase {
    s32 id;                 // a FontId
    ImageRecord* image;
    PaletteRecord* palette; // null for an image without one
    u64 texWord;            // the GS TEX0 register of the image and the palette
    s32 imagePacketQwc;     // the packet that uploads the image, and its size
    u8* imagePacket;
    s32 palettePacketQwc;   // the packet that uploads the palette, and its size
    u8* palettePacket;
    s32 glyphCount;
    FontGlyph* glyphs;      // sorted by character
    u32 uploadMask;         // the font's bit in the frame's uploadedFonts

    Font* Clone(f32 scaleX, f32 scaleY);
    s32 Has(s32 c);
    f32 Width(s32 c);
    void Begin(Vec4U* clip, GifWriter* writer);
    void Flush(GifWriter* writer);
    f32 Draw(f32 x, f32 y, s32 c, u32 color, GifWriter* writer);
    void DrawTurned(f32 x, f32 y, s32 c, u32 color, GifWriter* writer);
    void DrawFrame(FrameStyle* style, TextBoxLayout* layout, GifWriter* writer);
};

// Returns the height of a line of text in a font at its scale.
inline f32 GetFontLineHeight(const FontBase* font)
{
    return (f32)font->height * font->sy;
}

#endif
