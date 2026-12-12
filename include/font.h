// SPDX-License-Identifier: CC0-1.0
// The font (Font), a C++ class with virtual functions, and its abstract base (FontBase). Written
// for this project from what retail's code does (matching/config/us/tables.tsv, kinds.tsv).
//
// FontBase holds what every font has, its metrics and a small stack of scales, and declares the
// methods text is measured and drawn with; of those it defines only the clip rectangle's (Begin
// sets it, End puts the full screen back). Font adds the font's images and glyph table and
// defines the rest. GCC 2.95 puts a class's vtable pointer after its own fields, so FontBase's is
// at 0x4C and Font's fields follow it. src/game/font.cpp defines the methods, so the compiler
// writes both vtables there: Font's, then FontBase's (0x24A220, g_fontMethods, and 0x58 bytes
// on), FontBase's abstract slots holding the runtime's pure-virtual handler (HandleAbstractCall).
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

// An image record (g_imageRecordsA holds them; a font points to one at +0x54): UploadFontImages reads
// AddFontImagesToFrame sends the two words at +0x10 to the packet.
// AddFontImagesToFrame sends the two words at +0x10 to the packet).
struct ImageRecord {
    u16 width;              // 0x0
    u16 height;             // 0x2
    u32 flags;                       // 0x4
    u8 pixelFormat;                  // 0x8
    u8 bufferWidth;                  // 0x9
    u16 bumpSize;                    // 0x0A
    u32 bytes;                       // 0x0C: its size (ReadImageRecordA)
    union {
        s32 dataOffset; // 0x10: as read from the file, an offset
        u8* data;       // the pixels, made absolute in the level's image data by ReadImageRecordA
    };
    s32 blockCount;     // 0x14: the size in 16-byte blocks (ReadImageRecordA)
    u64 texWord;        // 0x18
};
typedef char check_ImageRecord[sizeof(ImageRecord) == 0x20 ? 1 : -1];   // 32-byte records (g_imageRecordsA, LoadFont)

// A palette record (g_imageRecordsB holds them; a font points to one at +0x58; same readers).
struct PaletteRecord {
    u32 flags;                 // 0x0
    u16 colorCount;            // 0x4
    u16 bumpSize;              // 0x06
    union {
        s32 dataOffset; // 0x08: as read from the file, an offset
        u8* data;       // the colors, made absolute in the level's image data by ReadImageRecordB
    };
    s32 blockCount;     // 0x0C
    u64 texWordBits;    // 0x10
};
typedef char check_PaletteRecord[sizeof(PaletteRecord) == 0x18 ? 1 : -1];   // 24-byte records (g_imageRecordsB, LoadFont)

// A glyph of the table at +0x7C, 8 bytes, sorted by key (FindFontGlyph searches it).
struct FontGlyph {
    u16 key;            // 0x00
    u16 u;              // 0x02
    u16 v;              // 0x04
    u16 w;              // 0x06
};
typedef char check_FontGlyph[sizeof(FontGlyph) == 8 ? 1 : -1];   // `n << 3` bytes loaded (LoadFont)

struct FontScale { f32 x, y; };

struct Vec4U;
struct PacketWriter;
struct FrameStyle;
struct TextBoxLayout;

// The metrics every font has and the methods a font draws text with.
struct FontBase {
    s32 f00;                // 0x00
    s32 advance;            // 0x04: width of a character the table lacks (Width, Draw)
    s32 height;             // 0x08: line height in texels
    s32 depth;              // 0x0C: how many scales the stack holds
    FontScale stack[4];     // 0x10: the pushed (x, y) scales
    s32 useTestWord;        // 0x30
    u8 pad34[4];            // 0x34
    union {
        s64 testWord;       // 0x38: a register word used when useTestWord is set (Font::Begin)
        u64 testWordU;
    };
    s32 drawZ;              // 0x40: the texture word passed to AddGifXyzfRegListEntry
    f32 sx;                 // 0x44: horizontal scale
    f32 sy;                 // 0x48: vertical scale
                            // 0x4C: the vtable pointer

    // A new copy of the font, its scales multiplied by scaleX and scaleY.
    virtual Font* Clone(f32 scaleX, f32 scaleY) = 0;
    // Whether the font has a glyph for the character c.
    virtual s32 Has(s32 c) = 0;
    // The advance of the character c at the current scale.
    virtual f32 Width(s32 c) = 0;
    // Starts a run of characters: the clip rectangle (none for null), then what the font draws
    // with.
    virtual void Begin(Vec4U* clip, PacketWriter* writer);
    // Continues a run in this font after the text changed font.
    virtual void Flush(PacketWriter* writer) = 0;
    // Draws the character c at x, y in the color; returns its advance.
    virtual f32 Draw(f32 x, f32 y, s32 c, u32 color, PacketWriter* writer) = 0;
    // Ends a run: the full screen again when it had a clip rectangle.
    virtual void End(Vec4U* clip, PacketWriter* writer);
    // Draws the character c turned a quarter turn at x, y, as a packet of its own.
    virtual void DrawTurned(f32 x, f32 y, s32 c, u32 color, PacketWriter* writer) = 0;
    // Draws a frame in the style around the layout's rectangle.
    virtual void DrawFrame(FrameStyle* style, TextBoxLayout* layout, PacketWriter* writer) = 0;
};

// A loaded font: its images, its texture word and its glyph table. Clone allocates 0x88 bytes;
// a text reader holds one for the font codes of its text (TextReader::inlineFont).
struct Font : FontBase {
    s32 id;                 // 0x50: index in g_fonts (LoadFont)
    ImageRecord* imgA;      // 0x54
    PaletteRecord* imgB;    // 0x58
    u8 pad5C[4];            // 0x5C
    union {
        s64 texWord;        // 0x60: the 64-bit register word (bits 30..33 give the texture size)
        u64 texWordU;
    };
    s32 imageTagCount;      // 0x68
    void* imageTagData;     // 0x6C: a copy of the images' DMA packet in front memory, which DetachPacketBufferCopy
                            //       fills through its void** for any packet (UploadFontImages); AddFontImagesToFrame sends it
    s32 paletteTagCount;    // 0x70
    void* paletteTagData;   // 0x74: the same for the palettes' packet
    s32 glyphCount;         // 0x78
    FontGlyph* glyphs;      // 0x7C
    u32 mask;               // 0x80: bit in g_buildFrame->flags marking the state as sent
    u8 pad84[4];            // 0x84

    Font* Clone(f32 scaleX, f32 scaleY);
    s32 Has(s32 c);
    f32 Width(s32 c);
    void Begin(Vec4U* clip, PacketWriter* writer);
    void Flush(PacketWriter* writer);
    f32 Draw(f32 x, f32 y, s32 c, u32 color, PacketWriter* writer);
    void DrawTurned(f32 x, f32 y, s32 c, u32 color, PacketWriter* writer);
    void DrawFrame(FrameStyle* style, TextBoxLayout* layout, PacketWriter* writer);
};

// The level's fonts, an array of g_fontCount fonts LoadFonts allocates (font.cpp defines the
// pointer).
extern Font* g_fontRecords;

#endif
