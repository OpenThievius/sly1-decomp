// SPDX-License-Identifier: CC0-1.0
// The font (Font), a C++ class with virtual functions, and its abstract base (FontBase).
//
// FontBase holds what every font has, its metrics and a small stack of scales, and declares the
// methods text is measured and drawn with; of those it defines only the clip rectangle's (Begin
// sets it, End puts the full screen back). Font adds the font's images and glyph table and
// defines the rest. FontBase's vtable pointer follows its own fields and Font's fields follow it.
// src/game/font.cpp defines the methods and holds both vtables: Font's, then FontBase's
// (g_fontMethods), whose abstract slots hold the runtime's pure-virtual handler
// (HandleAbstractCall).
#ifndef FONT_H
#define FONT_H

#include "common.h"

struct Font;

// The fonts by id, the index g_fonts registers each under (LoadFont, GetFontById): every world
// holds its fonts and gives each its id. A text's '&' code names a font by the key
// g_fontEscapeKeys gives its id (font.cpp). From the glyphs of the fonts of PAL's and US's worlds:
enum FontId {
    FONT_ID_DEFAULT = 0,        // the text font, g_defaultFont ("&0")
    FONT_ID_ICONS = 1,          // the buttons', sticks' and memory card's glyphs ("&2X&." is Cross)
    FONT_ID_COUNTER = 2,        // the counters' and timers' digits and the frames' glyphs ("&1")
    FONT_ID_FALLBACK_A = 3,     // glyphs the others lack, the key's and the vault's ("&3k&.")
    FONT_ID_FALLBACK_B = 4      // the same ("&4"); the gauge's and the movie selector's glyphs
};

// The number of fonts the registry holds (g_fonts), one per escape key of the text reader's "&"
// code.
#define FONT_SLOT_COUNT 5

// An image record (g_imageRecordsA holds them; a font points to one at Font::imgA):
// UploadFontImages reads it and AddFontImagesToFrame sends data and blockCount to the packet.
struct ImageRecord {
    u16 width;
    u16 height;
    u32 flags;
    u8 pixelFormat;
    u8 bufferWidth;
    u16 bumpSize;
    u32 bytes;                       // its size (ReadImageRecordA)
    union {
        s32 dataOffset; // as read from the file, an offset
        u8* data;       // the pixels, made absolute in the level's image data by ReadImageRecordA
    };
    s32 blockCount;     // the size in 16-byte blocks (ReadImageRecordA)
    u64 texWord;
};
typedef char check_ImageRecord[sizeof(ImageRecord) == 0x20 ? 1 : -1];   // 32-byte records (g_imageRecordsA, LoadFont)

// A palette record (g_imageRecordsB holds them; a font points to one at Font::imgB; same readers).
struct PaletteRecord {
    u32 flags;
    u16 colorCount;
    u16 bumpSize;
    union {
        s32 dataOffset; // as read from the file, an offset
        u8* data;       // the colors, made absolute in the level's image data by ReadImageRecordB
    };
    s32 blockCount;
    u64 texWord;        // the CLUT bits of the GS TEX0 word
};
typedef char check_PaletteRecord[sizeof(PaletteRecord) == 0x18 ? 1 : -1];   // 24-byte records (g_imageRecordsB, LoadFont)

// A glyph of the table at Font::glyphs, 8 bytes, sorted by key (FindFontGlyph searches it).
struct FontGlyph {
    u16 key;
    u16 u;
    u16 v;
    u16 w;
};
typedef char check_FontGlyph[sizeof(FontGlyph) == 8 ? 1 : -1];   // `n << 3` bytes loaded (LoadFont)

struct FontScale { f32 x, y; };

// The scales a font's stack holds (FontBase::stack).
#define FONT_SCALE_STACK_CAPACITY 4

struct Vec4U;
class GifWriter;
struct FrameStyle;
struct TextBoxLayout;

// The metrics every font has and the methods a font draws text with.
struct FontBase {
    s32 headerTag;          // FontHeader::headerTag (LoadFont); never read
    s32 advance;            // width of a character the table lacks (Width, Draw)
    s32 height;             // line height in texels
    s32 depth;              // how many scales the stack holds
    FontScale stack[FONT_SCALE_STACK_CAPACITY]; // the pushed (x, y) scales
    s32 useTestWord;
    u64 testWord;           // the GS TEST word drawn with when useTestWord is set (Font::Begin)
    s32 drawZ;              // the texture word passed to AddGifXyzfRegListEntry
    f32 sx;                 // horizontal scale
    f32 sy;                 // vertical scale
                            // 0x4C: the vtable pointer

    // A new copy of the font, its scales multiplied by scaleX and scaleY.
    virtual Font* Clone(f32 scaleX, f32 scaleY) = 0;
    // Whether the font has a glyph for the character c.
    virtual s32 Has(s32 c) = 0;
    // The advance of the character c at the current scale.
    virtual f32 Width(s32 c) = 0;
    // Starts a run of characters: the clip rectangle (none for null), then what the font draws
    // with.
    virtual void Begin(Vec4U* clip, GifWriter* writer);
    // Continues a run in this font after the text changed font.
    virtual void Flush(GifWriter* writer) = 0;
    // Draws the character c at x, y in the color; returns its advance.
    virtual f32 Draw(f32 x, f32 y, s32 c, u32 color, GifWriter* writer) = 0;
    // Ends a run: the full screen again when it had a clip rectangle.
    virtual void End(Vec4U* clip, GifWriter* writer);
    // Draws the character c turned a quarter turn at x, y, as a packet of its own.
    virtual void DrawTurned(f32 x, f32 y, s32 c, u32 color, GifWriter* writer) = 0;
    // Draws a frame in the style around the layout's rectangle.
    virtual void DrawFrame(FrameStyle* style, TextBoxLayout* layout, GifWriter* writer) = 0;
};

// A loaded font: its images, its texture word and its glyph table. Clone allocates 0x88 bytes;
// a text reader holds one for the font codes of its text (TextReader::inlineFont).
struct Font : FontBase {
    s32 id;                 // index in g_fonts, the header's id byte (LoadFont; CopyFont copies it); never read
    ImageRecord* imgA;
    PaletteRecord* imgB;
    u64 texWord;            // the GS TEX0 word (bits 30..33 give the texture size)
    s32 imageTagCount;
    u8* imageTagData;       // a copy of the images' DMA packet in front memory (DetachPacketBufferCopy,
                            //       UploadFontImages); AddFontImagesToFrame sends it
    s32 paletteTagCount;
    u8* paletteTagData;     // the same for the palettes' packet
    s32 glyphCount;
    FontGlyph* glyphs;
    u32 mask;               // bit in g_buildFrame->flags marking the state as sent

    Font* Clone(f32 scaleX, f32 scaleY);
    s32 Has(s32 c);
    f32 Width(s32 c);
    void Begin(Vec4U* clip, GifWriter* writer);
    void Flush(GifWriter* writer);
    f32 Draw(f32 x, f32 y, s32 c, u32 color, GifWriter* writer);
    void DrawTurned(f32 x, f32 y, s32 c, u32 color, GifWriter* writer);
    void DrawFrame(FrameStyle* style, TextBoxLayout* layout, GifWriter* writer);
};

#endif
