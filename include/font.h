// SPDX-License-Identifier: CC0-1.0
// The font (Font), a C++ class with virtual functions (GCC vtable g_fontMethods, 0x88 bytes).
// Written for this project from what retail's code does (config/us/tables.tsv, kinds.tsv).
//
// Retail's table has the vptr at +0x4C, and g_fontMethods+0x58 is the vtable of the abstract base
// (its slots are the pure-virtual stub HandleAbstractCall, except slot 4 = SetFontClipRect and slot 7 =
// ResetFontClipRect). The class is modelled as a plain struct with an explicit vptr whose entries are
// GCC 2.95's {s16 delta; s16 index; fn}: no `virtual`, so GCC emits no vtable or thunk of its own
// (the tables are defined in src/main/font.cpp, the class's own methods in the same file). A
// call is `self->vt->fnN((u8*)self + self->vt->adjN, ...)`, the delta adjusting `this`.
// Entry 0 is {offset-to-top, rtti} = {0, 0, 0}, so the first virtual is entry 1.
#ifndef FONT_H
#define FONT_H

#include "common.h"
#include "vtable_entry.h"

struct Font;

// An image record (g_imageRecordsA holds them; a font points to one at +0x54): UploadFontImages reads
// AddFontImagesToFrame sends the two words at +0x10 to the packet.
// AddFontImagesToFrame sends the two words at +0x10 to the packet).
struct ImageRecord {
    union {
        s32 w0;             // 0x0
        struct {
            u16 width;         // 0x0
            u16 height;        // 0x2
        };
    };
    u32 flags;                       // 0x4
    u8 pixelFormat;                  // 0x8
    u8 bufferWidth;                  // 0x9
    u16 bumpSize;                    // 0x0A
    u32 bytes;                       // 0x0C: its size (ReadImageRecordA)
    union {
        s32 dataOffset; // 0x10: as read from the file, an offset
        void* data;     // made absolute by ReadImageRecordA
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
        void* data;     // made absolute by ReadImageRecordA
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

struct FontVt {
    s16 adj0; s16 idx0; void* fn0;                                             // 0x00
    s16 adj1; s16 idx1; Font* (*clone)(Font* self, f32 sx, f32 sy);            // 0x08
    s16 adj2; s16 idx2; s32 (*has)(Font* self, s32 key);                       // 0x10
    s16 adj3; s16 idx3; f32 (*width)(Font* self, s32 key);                     // 0x18
    s16 adj4; s16 idx4; void (*begin)(Font* self, Vec4U* clip, PacketWriter* s); // 0x20
    s16 adj5; s16 idx5; void (*flush)(Font* self, PacketWriter* s);            // 0x28
    s16 adj6; s16 idx6; f32 (*draw)(f32 x, f32 y, Font* self, s32 key, s32 color, PacketWriter* s); // 0x30
    s16 adj7; s16 idx7; void (*end)(Font* self, Vec4U* clip, PacketWriter* s); // 0x38
    s16 adj8; s16 idx8; void (*drawTurned)(Font* self, s32 key, u32 color, PacketWriter* s, f32 x, f32 y); // 0x40
    s16 adj9; s16 idx9; void (*drawBox)(Font* self, void* item, void* rect, void* s); // 0x48
};

// The object: its first 0x4C bytes are the font's metrics and a small stack of scales
// (PushFontScale pushes, PopFontScale pops, CopyFontMetrics copies), then the vptr.
// CloneFont (slot 1) allocates 0x88 bytes; InitTextReader builds one at +0x10 of the text
// state (its vptr store is at +0x5C).
struct Font {
    s32 f00;                // 0x00
    s32 advance;            // 0x04: width of a character the table lacks (GetFontCharWidth, DrawFontGlyph)
    s32 height;             // 0x08: line height in texels
    s32 depth;              // 0x0C: how many scales the stack holds
    FontScale stack[4];     // 0x10: the pushed (x, y) scales
    s32 useTestWord;        // 0x30
    u8 pad34[4];            // 0x34
    union {
        s64 testWord;       // 0x38: a register word used when f30 is set (BeginFontDraw)
        u64 testWordU;
    };
    s32 drawZ;              // 0x40: the texture word passed to AddGifXyzfRegListEntry
    f32 sx;                 // 0x44: horizontal scale
    f32 sy;                 // 0x48: vertical scale
    const FontVt* vt;       // 0x4C
    s32 id;                 // 0x50: index in g_fonts (LoadFont)
    ImageRecord* imgA;      // 0x54
    PaletteRecord* imgB;    // 0x58
    u8 pad5C[4];            // 0x5C
    union {
        s64 texWord;        // 0x60: the 64-bit register word (bits 30..33 give the texture size)
        u64 texWordU;
    };
    s32 imageTagCount;      // 0x68
    void* imageTagData;     // 0x6C
    s32 paletteTagCount;    // 0x70
    void* paletteTagData;   // 0x74
    s32 glyphCount;         // 0x78
    FontGlyph* glyphs;      // 0x7C
    u32 mask;               // 0x80: bit in g_buildFrame->flags marking the state as sent
    u8 pad84[4];            // 0x84

    // A copy at the scales (sx, sy), through its table's entry 1 (SetupBinocucomScreen).
    Font* Clone(f32 sx, f32 sy) { return vt->clone((Font*)((u8*)this + vt->adj1), sx, sy); }
    // Whether the font has a glyph for `c`, through its table's entry 2.
    s32 Has(s32 c) { return vt->has((Font*)((u8*)this + vt->adj2), c); }
    // Entries 3 to 7, as DrawAlignedText calls them: a character's width, then the begin, flush,
    // draw and end of a run of characters.
    f32 Width(s32 c) { return vt->width((Font*)((u8*)this + vt->adj3), c); }
    void Begin(Vec4U* clip, PacketWriter* s) { vt->begin((Font*)((u8*)this + vt->adj4), clip, s); }
    void Flush(PacketWriter* s) { vt->flush((Font*)((u8*)this + vt->adj5), s); }
    f32 Draw(f32 x, f32 y, s32 c, s32 color, PacketWriter* s) { return vt->draw(x, y, (Font*)((u8*)this + vt->adj6), c, color, s); }
    void End(Vec4U* clip, PacketWriter* s) { vt->end((Font*)((u8*)this + vt->adj7), clip, s); }
};

typedef char check_Font[sizeof(Font) == 0x88 ? 1 : -1];

// The font's method table (font.cpp defines it, in .rodata), and the level's fonts, an array of
// g_fontCount fonts LoadFonts allocates (font.cpp defines the pointer).
extern const VtableEntry g_fontMethods[22];
extern Font* g_fontRecords;

#endif
