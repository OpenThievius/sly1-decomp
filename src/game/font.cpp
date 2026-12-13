// SPDX-License-Identifier: CC0-1.0
// The fonts and text, 0x15C178 to 0x15E6A8 (its .rodata from 0x24A220, its .data from
// 0x262250): the font registry, measuring, wrapping and drawing strings, the font's methods
// (Font and its abstract base FontBase, include/font.h), glyph drawing and frames, loading and
// image upload, and the text reader with its color, font and scale codes. Its .rodata is the two
// vtables the compiler writes for the font's classes (g_fontMethods), which come after a file's
// literals and jump tables (matching/docs/AGENT_WORKFLOW.md, "Finding
// and proving a file"): they end the range's .rodata at 0x24A2D0, consistent with this file but
// not proving its start. Its edges are cut by role only, from the object cycler
// (object_cycler.cpp) and to the render frames (render_frame.cpp); the cut before could lie
// from 0x15C0A0 to 0x15C178, the one after from 0x15E5F0 to 0x15E6A8. The name is ours, after
// its role.
#include "common.h"
#include "effect_spawner.h"
#include "vu0.h"
#include "asm_func.h"
#include "system.h"
#include "effect_owner.h"
#include "effect.h"
#include "shapes.h"
#include "active_set_solver.h"
#include "list_iter.h"
#include "transform_object.h"
#include "object_group.h"
#include "cursor_animator.h"
#include "object_cycler.h"
#include "scaling_volume.h"
#include "world.h"
#include "globals.h"
#include "deferred_request.h"
#include "color_fade.h"
#include "base_object.h"
#include "packet_writer.h"
#include "font.h"
#include "render_frame.h"
#include "text_reader.h"
#include "text_box_layout.h"
#include "scope_marker.h"
#include "vu0.h"
#include "functions/buffered_stream.h"
#include "functions/heap.h"
#include "functions/packet_writer.h"
#include "functions/texture_upload.h"
#include "functions/game_progress.h"
#include "font_frame.h"
#include "gs_registers.h"
#include "bump_allocator.h"
#include "screen_to_gs.h"
#ifdef VERSION_EU
#include "pal_text_reader.h"
#include "functions/text_format.h"
#include "functions/world.h"

// PAL's rewind of its own reader, which the readers' constructors call before it.
void RewindTextReader(PalTextReader* self);
#endif

// The 0x10 bytes at the start of a font in the stream LoadFont reads (the glyph table follows).
struct FontHeader {
    u16 imageIndex;      // 0x0: the entry of g_imageRecordsA
    u16 paletteIndex;    // 0x2: the entry of g_imageRecordsB, 0xFFFF for none
    u8 b4;               // 0x4: copied to the font's f00
    u8 advance;          // 0x5
    u8 height;           // 0x6
    u8 id;               // 0x7: the index in g_fonts
    f32 scale;           // 0x8
    u16 glyphCount;      // 0xC
    u16 padE;
};

extern Font* g_fonts[];
extern Font* g_defaultFont;
extern s8 g_fontEscapeKeys[];
extern s32 g_fontCount;
extern s32 g_glyphUOffset;
extern s32 g_glyphVOffset;

// The number of fonts the registry holds, one per escape key of the text reader's "&" code.
#define FONT_SLOT_COUNT 5
// FontHeader's paletteIndex for a font without a palette.
#define FONT_NO_PALETTE 0xFFFF

// The whole 640 by 224 field (PAL's 256), as the scissor rectangle a text draw restores.
#define FONT_FULL_SCISSOR GS_SCISSOR(0, 639, 0, GS_FIELD_HEIGHT - 1)

// The GS state a glyph is drawn with: the alpha test always fails and writes the color only
// (so text never writes depth), blended over what is behind, the texture filtered and clamped.
#define FONT_DEFAULT_TEST GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS)
#define FONT_TEX1 GS_TEX1_FILTER(GS_FILTER_LINEAR, GS_FILTER_LINEAR)
#define FONT_CLAMP GS_CLAMP(GS_WRAP_CLAMP, GS_WRAP_CLAMP)
#define FONT_SPRITE_PRIM (GS_PRIM_SPRITE | GS_PRIM_TEXTURED | GS_PRIM_BLEND | GS_PRIM_ANTIALIAS | GS_PRIM_UV)

// The color a text reader starts with: opaque, every channel at half intensity (the GS's 1.0).
#define TEXT_READER_START_COLOR 0xFF808080
#define FONT_STRIP_PRIM (GS_PRIM_TRIANGLE_STRIP | GS_PRIM_TEXTURED | GS_PRIM_BLEND | GS_PRIM_ANTIALIAS | GS_PRIM_UV)
// A glyph sprite's register list: its color, then a UV and a position for each of two corners.
#define FONT_SPRITE_REGS GIF_REGS5(GIF_REG_RGBAQ, GIF_REG_UV, GIF_REG_XYZF2, GIF_REG_UV, GIF_REG_XYZF2)
// A turned glyph's register list: its color, then a UV and a position for each of four corners.
#define FONT_STRIP_REGS GIF_REGS9(GIF_REG_RGBAQ, GIF_REG_UV, GIF_REG_XYZF2, GIF_REG_UV, GIF_REG_XYZF2, \
                                  GIF_REG_UV, GIF_REG_XYZF2, GIF_REG_UV, GIF_REG_XYZF2)

// A layout color (0xAABBGGRR, alpha 0 to 255) as the GS's RGBAQ wants it: the alpha halved,
// rounding up, to the GS's 0 to 128 range.
static inline u32 FontColorToGs(u32 color)
{
    return (color & 0xFFFFFF) | ((((color >> 24) + 1) & 0x1FE) << 23);
}

// Whether a rectangle from (left, top) to (right, bottom) touches the screen.
#define FONT_IS_ON_SCREEN(left, top, right, bottom) \
    (0.0f <= (right) && (left) <= SCREEN_WIDTH && 0.0f <= (bottom) && (top) <= SCREEN_HEIGHT)

void CopyFont(Font*, Font*);
void RewindTextReader(TextReader* self);
#ifdef VERSION_EU
FontGlyph* FindFontGlyph(Font* self, u16 key);
#else
FontGlyph* FindFontGlyph(Font* self, u8 key);
#endif
s32 AddFontImagesToFrame(Font* self, PacketWriter* writer);
s32 WrapFontString(Font* self, u8* text, f32 limit);
void SetTextDefaultColor(TextReader* self, LayoutRgba* color);
s32 ReadTextChar(TextReader* self);
Font* FindFontByKeyChar(s32 keyChar);
void PopFontScale(Font* font);
void PushFontScale(Font* font, f32 scaleX, f32 scaleY);
void DrawFontQuad(Font* self, u32 color, f32 x0, f32 y0, f32 x1, f32 y1,
                   f32 u0, f32 v0, f32 u1, f32 v1, PacketWriter* writer);

// A character's glyph, the character passed as a signed char (FindFontGlyph itself takes it
// unsigned). PAL's characters are 16-bit, and so are the keys its FindFontGlyph takes.
#ifdef VERSION_EU
static inline FontGlyph* FindGlyphForChar(Font* self, u16 key)
{
    return FindFontGlyph(self, key);
}
#else
static inline FontGlyph* FindGlyphForChar(Font* self, s8 key)
{
    return ((FontGlyph* (*)(Font*, s8))FindFontGlyph)(self, key);
}
#endif

// The height in texels of the font's texture: TEX0's TH field (bits 30 to 33) is its log2.
static inline s32 FontTextureHeight(Font* self)
{
    s32 log2Height = (s32)((self->texWordU >> 30) & 0xF);
    return 1 << log2Height;
}

// A texel coordinate in the GS's 12.4 fixed point.
#define GS_TEXEL(texel) ((texel) << 4)

// Forgets the default font.
void ClearDefaultFont(void)
{
    g_defaultFont = NULL;
}

// True when the id is not -1 and a font is registered under it.
s32 IsFontLoaded(s32 id)
{
    if (id == -1 || g_fonts[id] == NULL) {
        return 0;
    }
    return 1;
}

// The font registered under an id, the default font when none is, 0 for -1.
Font* GetFontById(s32 id)
{
    if (id == -1) {
        return NULL;
    }
    Font* font = g_fonts[id];
    if (font != NULL) {
        return font;
    }
    return g_defaultFont;
}

// Looks a character up in the table of the font escape keys and returns the font of the same
// slot, or 0; the text reader uses it for its "&" font changes.
#ifdef VERSION_EU
// PAL takes the key as an unsigned 16-bit value and also matches it against the wide form of each
// escape key (g_fontEscapeWideKeys).
extern u16 g_fontEscapeWideKeys[];

Font* FindFontByKeyChar(s32 keyChar)
{
    u16 key = (u16)keyChar;
    s32 slot = 0;
    while (slot < FONT_SLOT_COUNT && key != (u8)g_fontEscapeKeys[slot] && key != g_fontEscapeWideKeys[slot]) {
        slot++;
    }
    if (slot < FONT_SLOT_COUNT) {
        return g_fonts[slot];
    }
    return NULL;
}
#else
Font* FindFontByKeyChar(s32 keyChar)
{
    s8 key = (s8)keyChar;
    s32 slot = 0;
    while (slot < FONT_SLOT_COUNT && key != g_fontEscapeKeys[slot]) {
        slot++;
    }
    if (slot < FONT_SLOT_COUNT) {
        return g_fonts[slot];
    }
    return NULL;
}
#endif

// Copies the font's sizes, scale and the scale stack to another font.
void CopyFontMetrics(Font* src, Font* dst)
{
    dst->f00 = src->f00;
    dst->advance = src->advance;
    dst->height = src->height;
    dst->sx = src->sx;
    dst->sy = src->sy;
    dst->depth = src->depth;
    CopyMemory(dst->stack, src->stack, src->depth * sizeof(FontScale));
    dst->useTestWord = src->useTestWord;
    dst->testWord = src->testWord;
    dst->drawZ = src->drawZ;
}

// Limits drawing (the GS's scissor) to the clip rectangle rect (x, y, width, height, in screen
// units, y converted to the field's lines); does nothing for a null rectangle.
void FontBase::Begin(Vec4U* rect, PacketWriter* writer)
{
    if (rect != NULL) {
        s32 right = (s32)(rect->x + rect->z) - 1;
        s32 bottom = (s32)((rect->y + rect->w) * GS_LINES_PER_UNIT) - 1;
        s32 top = (s32)(rect->y * GS_LINES_PER_UNIT);
        s32 left = (s32)rect->x;
        BeginGifTag(writer, 0, 1, GIF_REG_AD);
        AddGifRegisterWrite(writer, GS_SCISSOR_1, GS_SCISSOR(left, right, top, bottom));
    }
}

// Ends a text draw by restoring the full-screen scissor when a clip rectangle was set.
void FontBase::End(Vec4U* clip, PacketWriter* writer)
{
    if (clip != NULL) {
        BeginGifTag(writer, 0, 1, GIF_REG_AD);
        AddGifRegisterWrite(writer, GS_SCISSOR_1, FONT_FULL_SCISSOR);
    }
}

// The width of a string in this font (the sum of its characters' advances); 0 for a null string.
#ifdef VERSION_EU
// PAL: the same sum of the characters' advances, reading the bytes unsigned.
f32 MeasureFontString(Font* self, const u8* text)
{
    if (text == NULL) {
        return 0.0f;
    }
    const u8* cursor = text;
    f32 width = 0.0f;
    if (*cursor != 0) {
        do {
            f32 advance = self->Width(*cursor);
            cursor++;
            width += advance;
        } while (*cursor != 0);
    }
    return width;
}
#else
f32 MeasureFontString(Font* self, const char* text)
{
    if (text == NULL) {
        return 0.0f;
    }
    const char* cursor = text;
    f32 width = 0.0f;
    while (*cursor != 0) {
        width = width + self->Width(*cursor++);
    }
    return width;
}
#endif

#ifndef VERSION_EU
// The height of a string wrapped to a width in this font: line height times scale times the number
// of lines.
f32 MeasureFontStringHeight(Font* self, u8* text, f32 width)
{
    f32 lineHeight = (f32)self->height * self->sy;
    s32 lines = WrapFontString(self, text, width);
    return lineHeight * (f32)lines;
}

// Wraps a string in place to a width limit (0 meaning no limit) and returns its number of lines:
// the line's width is summed from the font's advances, and where it passes the limit the line
// breaks at its last space or tab, or at the character itself when it has none, by writing a
// newline there.
s32 WrapFontString(Font* self, u8* text, f32 limit)
{
    s32 lines = 1;
    s8* cursor = (s8*)text;
    f32 lineWidth = 0.0f;
    while (*cursor != 0) {
        s32 ch = *cursor;
        if (ch == '\n') {
            lineWidth = 0.0f;
            lines++;
        } else {
            lineWidth += self->Width(ch);
        }
        // Past the limit: break at the last space or tab of the line, or here when it has none
        if (limit != 0.0f && limit < lineWidth) {
            s8* scan = cursor;
            while (scan >= (s8*)text) {
                s8 prev = *scan;
                if (prev == '\n') {
                    break;
                }
                if (prev == ' ' || prev == '\t') {
                    cursor = scan;
                    lineWidth = 0.0f;
                    *cursor = '\n';
                    lines++;
                    break;
                }
                scan--;
            }
            if (lineWidth != 0.0f) {
                *cursor = '\n';
                lines++;
                lineWidth = 0.0f;
            }
        }
        cursor++;
    }
    return lines;
}
#endif

LINKER_REMNANT(func_0015C630);

// Draws a string with a font in a layout rectangle: begins the draw (with the clip), finds the
// first line's y from the vertical alignment, and for each line finds x from the horizontal
// alignment (start, center or end) and draws the characters, advancing by each glyph's width.
// A newline moves down one line height.
#ifdef VERSION_EU
// PAL: the same drawing, reading the bytes unsigned, with PAL's layout: its horizontal alignment in
// the base's verticalAlign word, its vertical one in verticalPlacement.
void DrawFontString(Font* self, u8* text, TextBoxLayout* layout, Vec4U* clip, PacketWriter* writer)
{
    f32 penX;
    f32 penY;
    s32 atLineStart = 1;
    self->Begin(clip, writer);
    // The first line's y: the top, or the text's height (one line per newline) up from the bottom
    // or centered
    if (layout->verticalPlacement == TEXT_ALIGN_START) {
        penY = layout->y;
    } else {
        f32 textHeight = (f32)self->height * self->sy;
        u8* scan = text;
        while (*scan) {
            if (*scan++ == '\n') {
                textHeight += (f32)self->height * self->sy;
            }
        }
        if (layout->verticalPlacement == TEXT_ALIGN_END) {
            penY = (layout->y + layout->h) - textHeight;
        } else {
            penY = layout->y + (layout->h - textHeight) * 0.5f;
        }
    }
    // Draw each line, starting it at x from the horizontal alignment of its own width
    u8* cursor = text;
    s32 byte;
    for (; (byte = *cursor) != 0; cursor = cursor + 1) {
        s32 ch = byte & 0xff;
        u8* next = cursor + 1;
        if (ch == '\n') {
            penY += (f32)self->height * self->sy;
            atLineStart = 1;
        } else {
            if (atLineStart) {
                if (layout->verticalAlign == TEXT_ALIGN_START) {
                    penX = layout->x;
                } else {
                    u8* scan = cursor;
                    f32 lineWidth = 0.0f;
                    if (ch != 0 && ch != '\n') {
                        do {
                            lineWidth += self->Width(*scan++);
                        } while (*scan != 0 && *scan != '\n');
                    }
                    if (layout->verticalAlign == TEXT_ALIGN_END) {
                        penX = (layout->x + layout->w) - lineWidth;
                    } else {
                        penX = layout->x + (layout->w - lineWidth) * 0.5f;
                    }
                }
                atLineStart = 0;
            }
            penX += self->Draw(penX, penY, *cursor, layout->color.value, writer);
        }
    }
    self->End(clip, writer);
}
#else
void DrawFontString(Font* self, const char* text, TextBoxLayout* layout, Vec4U* clip, PacketWriter* writer)
{
    const char* cursor;
    const char* next;
    s32 atLineStart = 1;
    f32 penX;
    f32 penY;
    self->Begin(clip, writer);
    // The first line's y: the top, or the text's height (one line per newline) up from the bottom
    // or centered
    if (layout->verticalAlign == TEXT_ALIGN_START) {
        penY = layout->y;
    } else {
        f32 scale = self->sy;
        f32 textHeight = (f32)self->height * scale;
        const char* scan = text;
        if (*scan != 0) {
            do {
                if (*scan++ == '\n') {
                    textHeight += (f32)self->height * scale;
                }
            } while (*scan != 0);
        }
        if (layout->verticalAlign == TEXT_ALIGN_END) {
            penY = (layout->y + layout->h) - textHeight;
        } else {
            penY = layout->y + (layout->h - textHeight) * 0.5f;
        }
    }
    // Draw each line, starting it at x from the horizontal alignment of its own width
    for (cursor = text; *cursor != 0; cursor = next) {
        char ch = *cursor;
        next = cursor + 1;
        if (ch == '\n') {
            atLineStart = 1;
            penY += (f32)self->height * self->sy;
        } else {
            if (atLineStart != 0) {
                if (layout->horizontalAlign == TEXT_ALIGN_START) {
                    penX = layout->x;
                } else {
                    const char* scan;
                    f32 lineWidth = 0.0f;
                    for (scan = cursor; *scan != 0 && *scan != '\n'; scan++) {
                        lineWidth += self->Width(*scan);
                    }
                    if (layout->horizontalAlign == TEXT_ALIGN_END) {
                        penX = (layout->x + layout->w) - lineWidth;
                    } else {
                        penX = layout->x + (layout->w - lineWidth) * 0.5f;
                    }
                }
                atLineStart = 0;
            }
            penX += self->Draw(penX, penY, *cursor, layout->color.value, writer);
        }
    }
    self->End(clip, writer);
}
#endif

// Pushes the font's current scale and makes the new one the first pushed scale times scaleX and
// scaleY. (The entry saves sx in both halves, so a pop gives back sx for sy too.)
void PushFontScale(Font* font, f32 scaleX, f32 scaleY)
{
    FontScale* saved = &font->stack[font->depth++];
    saved->x = font->sx;
    saved->y = font->sx;
    font->sx = font->stack[0].x * scaleX;
    font->sy = font->stack[0].y * scaleY;
}

// Takes the last scale off the font's scale stack and makes it current.
void PopFontScale(Font* font)
{
    font->depth--;
    FontScale* saved = &font->stack[font->depth];
    font->sx = saved->x;
    font->sy = saved->y;
}

// Allocates a copy of the font with its scales multiplied by scaleX and scaleY.
Font* Font::Clone(f32 scaleX, f32 scaleY)
{
    Font* copy = new Font;
    CopyFont(this, copy);
    copy->sx *= scaleX;
    copy->sy *= scaleY;
    return copy;
}

// Copies a font: its metrics plus its id, images, texture words, glyph table and mask.
void CopyFont(Font* self, Font* dst)
{
    CopyFontMetrics(self, dst);
    dst->id = self->id;
    dst->imgA = self->imgA;
    dst->imgB = self->imgB;
    dst->texWord = self->texWord;
    dst->imageTagCount = self->imageTagCount;
    dst->imageTagData = self->imageTagData;
    dst->paletteTagCount = self->paletteTagCount;
    dst->paletteTagData = self->paletteTagData;
    dst->glyphCount = self->glyphCount;
    dst->glyphs = self->glyphs;
    dst->mask = self->mask;
}

// True when the font has a glyph for the character.
s32 Font::Has(s32 key)
{
    return FindGlyphForChar(this, key) != NULL;
}

// The advance of one character: its glyph's width plus 1 times the scale, or the default
// advance when it has no glyph.
f32 Font::Width(s32 key)
{
    FontGlyph* glyph = FindGlyphForChar(this, key);
    return glyph == NULL ? sx * (f32)advance : (f32)(glyph->w + 1) * sx;
}

// Adds the font's image and palette transfers to the packet unless this frame already has them
// (tracked by the font's mask bit); returns whether it added them.
s32 AddFontImagesToFrame(Font* self, PacketWriter* writer)
{
    s32 added = (g_buildFrame->uploadedFonts & self->mask) == 0;
    if (added != 0) {
        CloseDmaTag(writer);
        AddDmaRefTag(writer, self->imageTagCount, self->imageTagData);
        AddDmaRefTag(writer, self->imgA->blockCount, self->imgA->data);
        if (self->imgB != NULL) {
            AddDmaRefTag(writer, self->paletteTagCount, self->paletteTagData);
            AddDmaRefTag(writer, self->imgB->blockCount, self->imgB->data);
        }
        BeginDmaTag(writer);
        g_buildFrame->uploadedFonts |= self->mask;
    }
    return added;
}

// Starts a text draw: sets the clip rectangle, adds the font's images if needed (waiting for
// their upload), and writes the GS state (alpha test, blending, texture, filtering, clamping,
// sprites) and the register list of the glyph sprites that follow.
void Font::Begin(Vec4U* clip, PacketWriter* writer)
{
    FontBase::Begin(clip, writer);
    s32 uploaded = AddFontImagesToFrame(this, writer);
    BeginGifTag(writer, 6, 1, GIF_REG_AD);
    if (uploaded != 0) {
        AddGifRegisterWrite(writer, GS_TEXFLUSH, 0);
    }
    s64 test = FONT_DEFAULT_TEST;
    if (useTestWord != 0) {
        test = testWord;
    }
    AddGifRegisterWrite(writer, GS_TEST_1, test);
    AddGifRegisterWrite(writer, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRegisterWrite(writer, GS_TEX0_1, texWord);
    AddGifRegisterWrite(writer, GS_TEX1_1, FONT_TEX1);
    AddGifRegisterWrite(writer, GS_CLAMP_1, FONT_CLAMP);
    AddGifRegisterWrite(writer, GS_PRIM, FONT_SPRITE_PRIM);
    BeginGifRegListTag(writer, 5, FONT_SPRITE_REGS);
}

// When the text reader switches font in the middle of a draw, adds the new font's images if
// needed and points the GS at its texture before the sprites go on.
void Font::Flush(PacketWriter* writer)
{
    s32 uploaded = AddFontImagesToFrame(this, writer);
    BeginGifTag(writer, 6, 1, GIF_REG_AD);
    if (uploaded != 0) {
        AddGifRegisterWrite(writer, GS_TEXFLUSH, 0);
    }
    AddGifRegisterWrite(writer, GS_TEX0_1, texWord);
    AddGifRegisterWrite(writer, GS_PRIM, FONT_SPRITE_PRIM);
    BeginGifRegListTag(writer, 5, FONT_SPRITE_REGS);
}

// Writes one glyph's sprite (its color, then the UV and position of its top left and bottom
// right corners) at x, y with the font's scale and the color, when it is on the screen.
// Returns the advance (glyph width plus 1, or the font's default advance for a missing glyph,
// times the scale).
f32 Font::Draw(f32 x, f32 y, s32 key, u32 color, PacketWriter* writer)
{
    FontGlyph* glyph = FindGlyphForChar(this, key);
    if (glyph != NULL) {
        s32 texHeight = FontTextureHeight(this);
        f32 drawHeight = (f32)height * sy;
        f32 drawWidth = (f32)glyph->w * sx;
        f32 right = x + drawWidth;
        f32 bottom = y + drawHeight;
        if (FONT_IS_ON_SCREEN(x, y, right, bottom)) {
            AddGifRegListFloat(writer, FontColorToGs(color), 0.0f);
            AddGifUvRegListEntry(writer, GS_TEXEL(glyph->u), GS_TEXEL(texHeight - glyph->v));
            AddGifXyzfRegListEntry(writer, ScreenToGs::X(x), ScreenToGs::Y(y), drawZ, 0);
            AddGifUvRegListEntry(writer, GS_TEXEL(glyph->u + glyph->w),
                                 GS_TEXEL(texHeight - (glyph->v + height)));
            AddGifXyzfRegListEntry(writer, ScreenToGs::X(right), ScreenToGs::Y(bottom), drawZ, 0);
        }
        return (f32)(glyph->w + 1) * sx;
    }
    return (f32)advance * sx;
}

// Draws one glyph turned a quarter turn (its width runs up the screen and its height across) at
// x, y with the color, when it is on the screen, as a packet of its own: the font's images when
// not yet in this frame, the GS state and a textured four-corner strip.
void Font::DrawTurned(f32 x, f32 y, s32 key, u32 color, PacketWriter* writer)
{
    FontGlyph* glyph = FindGlyphForChar(this, key);
    if (glyph != NULL) {
        s32 texHeight = FontTextureHeight(this);
        f32 drawHeight = (f32)height * sy;
        f32 drawWidth = (f32)glyph->w * sx;
        f32 right = x + drawHeight;
        f32 bottom = y + drawWidth;
        if (FONT_IS_ON_SCREEN(x, y, right, bottom)) {
            // The texture's corners, moved by half a texel (g_glyphUOffset, g_glyphVOffset)
            s32 u0 = GS_TEXEL(glyph->u) + g_glyphUOffset;
            s32 v0 = GS_TEXEL(texHeight - glyph->v) + g_glyphVOffset;
            s32 u1 = GS_TEXEL(glyph->u + glyph->w) + g_glyphUOffset;
            s32 v1 = GS_TEXEL(texHeight - (glyph->v + height)) + g_glyphVOffset;
            // The GS state of Begin, but a triangle strip
            s32 uploaded = AddFontImagesToFrame(this, writer);
            BeginGifTag(writer, 6, 1, GIF_REG_AD);
            if (uploaded != 0) {
                AddGifRegisterWrite(writer, GS_TEXFLUSH, 0);
            }
            u64 test = FONT_DEFAULT_TEST;
            if (useTestWord != 0) {
                test = testWord;
            }
            AddGifRegisterWrite(writer, GS_TEST_1, test);
            AddGifRegisterWrite(writer, GS_ALPHA_1, GS_ALPHA_NORMAL);
            AddGifRegisterWrite(writer, GS_TEX0_1, texWordU);
            AddGifRegisterWrite(writer, GS_TEX1_1, FONT_TEX1);
            AddGifRegisterWrite(writer, GS_CLAMP_1, FONT_CLAMP);
            AddGifRegisterWrite(writer, GS_PRIM, FONT_STRIP_PRIM);
            // The four corners: the glyph's width runs up the screen from its bottom, its height
            // across
            BeginGifRegListTag(writer, 9, FONT_STRIP_REGS);
            AddGifRegListFloat(writer, FontColorToGs(color), 0.0f);
            AddGifUvRegListEntry(writer, u0, v0);
            s32 gsLeft = ScreenToGs::X(x);
            s32 gsBottom = ScreenToGs::Y(bottom);
            AddGifXyzfRegListEntry(writer, gsLeft, gsBottom, drawZ, 0);
            AddGifUvRegListEntry(writer, u1, v0);
            s32 gsTop = ScreenToGs::Y(y);
            AddGifXyzfRegListEntry(writer, gsLeft, gsTop, drawZ, 0);
            AddGifUvRegListEntry(writer, u0, v1);
            s32 gsRight = ScreenToGs::X(right);
            AddGifXyzfRegListEntry(writer, gsRight, gsBottom, drawZ, 0);
            AddGifUvRegListEntry(writer, u1, v1);
            AddGifXyzfRegListEntry(writer, gsRight, gsTop, drawZ, 0);
            End(NULL, &g_gsPacketWriter);
        }
    }
}

// Writes one sprite of a frame: the color, then the texture area u0, v0 to u1, v1 (in texels)
// on the screen rectangle from x0, y0 to x1, y1.
void DrawFontQuad(Font* self, u32 color, f32 x0, f32 y0, f32 x1, f32 y1,
                   f32 u0, f32 v0, f32 u1, f32 v1, PacketWriter* writer)
{
    color = FontColorToGs(color);
    AddGifRegListFloat(writer, color, 0.0f);
    AddGifUvRegListEntry(writer, (s32)(u0 * GS_SUBPIXELS), (s32)(v0 * GS_SUBPIXELS));
    AddGifXyzfRegListEntry(writer, ScreenToGs::X(x0), ScreenToGs::Y(y0), self->drawZ, 0);
    AddGifUvRegListEntry(writer, (s32)(u1 * GS_SUBPIXELS), (s32)(v1 * GS_SUBPIXELS));
    AddGifXyzfRegListEntry(writer, ScreenToGs::X(x1), ScreenToGs::Y(y1), self->drawZ, 0);
}

// Draws a text frame (a border cut from one font glyph, FrameStyle) around the layout's
// rectangle with the style's padding and scale: the glyph's texture rectangle is cut at its
// middle into corners and edges, drawn as nine sprites around and over the rectangle.
void Font::DrawFrame(FrameStyle* style, TextBoxLayout* layout, PacketWriter* writer)
{
    FontGlyph* glyph = FindGlyphForChar(this, style->glyph);
    if (glyph != NULL) {
        PushFontScale(style->font, style->scaleX, style->scaleY);
        // The frame's grid: x0 to x3 and y0 to y3 are the outer and inner edges of its corners,
        // the padding outside the layout's rectangle; u0 to u2 and v0 to v2 cut the glyph's
        // texture at its middle
        f32 top = layout->y;
        f32 scaleX = sx;
        f32 left = layout->x;
        s32 uRight = glyph->u + glyph->w;
        f32 x2 = left + layout->w + style->paddingX * scaleX;
        f32 cornerWidth = (f32)glyph->w * scaleX;
        f32 x1 = left - style->paddingX * scaleX;
        s32 texHeight = FontTextureHeight(this);
        s32 height = this->height;
        f32 scaleY = sy;
        s32 vTop = texHeight - glyph->v;
        f32 x0 = x1 - cornerWidth;
        s32 vBottom = texHeight - (glyph->v + height);
        f32 u1 = (f32)((glyph->u + uRight) / 2);
        f32 v1 = (f32)((vTop + vBottom) / 2);
        f32 u0 = (f32)glyph->u;
        f32 y1 = top - style->paddingY * scaleY;
        f32 v0 = (f32)vTop;
        f32 x3 = x2 + cornerWidth;
        f32 y2 = top + layout->h + style->paddingY * scaleY;
        f32 y0 = y1 - (f32)height * scaleY;
        f32 y3 = y2 + (f32)height * scaleY;
        Begin(NULL, writer);
        f32 v2 = (f32)vBottom;
        f32 u2 = (f32)uRight;
        // The four corners, then the top, bottom, left and right edges and the middle, each
        // stretched from the glyph's middle texels
        DrawFontQuad(this, style->color, x0, y0, x1, y1, u0, v0, u1, v1, writer);
        DrawFontQuad(this, style->color, x2, y0, x3, y1, u1, v0, u2, v1, writer);
        DrawFontQuad(this, style->color, x0, y2, x1, y3, u0, v1, u1, v2, writer);
        DrawFontQuad(this, style->color, x2, y2, x3, y3, u1, v1, u2, v2, writer);
        DrawFontQuad(this, style->color, x1, y0, x2, y1, u1, v0, u1, v1, writer);
        DrawFontQuad(this, style->color, x1, y2, x2, y3, u1, v1, u1, v2, writer);
        DrawFontQuad(this, style->color, x0, y1, x1, y2, u0, v1, u1, v1, writer);
        DrawFontQuad(this, style->color, x2, y1, x3, y2, u1, v1, u2, v1, writer);
        DrawFontQuad(this, style->color, x1, y1, x2, y2, u1, v1, u1, v1, writer);
        PopFontScale(style->font);
        End(NULL, writer);
    }
}

// Loads a font from the stream: its header (the images, the sizes, the scale and the glyph
// count), registers it under its id, and allocates and reads the glyph table.
void LoadFont(Font* font, BufferedStream* stream)
{
    FontHeader header;
    ReadBufferedStreamBytes(stream, sizeof(FontHeader), &header);
    s32 id = header.id;
    font->id = id;
    g_fonts[id] = font;
    font->imgA = &g_imageRecordsA[header.imageIndex];
    font->imgB = header.paletteIndex != FONT_NO_PALETTE ? &g_imageRecordsB[header.paletteIndex] : NULL;
    s32 glyphCount = header.glyphCount;
    s32 b4 = header.b4;
    s32 advance = header.advance;
    s32 height = header.height;
    f32 scale = header.scale;
    font->f00 = b4;
    font->sx = scale;
    font->glyphCount = glyphCount;
    font->height = height;
    font->advance = advance;
    font->sy = scale;
    font->glyphs = (FontGlyph*)AllocateFrontMemory(glyphCount * sizeof(FontGlyph));
    ReadBufferedStreamBytes(stream, font->glyphCount * sizeof(FontGlyph), font->glyphs);
}

// Builds the packets that upload a font's glyph image (and its palette, if it has one) to the GS:
// allocates each one's space in video memory, sets the font's texture word and keeps the packet
// data in the font for AddFontImagesToFrame.
void UploadFontImages(Font* self, BumpAllocator* vram)
{
    FontUploadFrame packet;
    s32 address;

    InitGifPacket(&packet.a);
    address = AllocateBump(vram, self->imgA->bumpSize);
    BuildImageTexRegister(self->imgA, address);
    self->texWordU = self->imgA->texWord;
    UsePacketBufferMemory(&packet.a, sizeof(packet.buf) / 16, packet.buf);
    StartImageUpload(self->imgA, address, &packet.a);
    DetachPacketBufferCopy(&packet.a, &self->imageTagCount, NULL, &self->imageTagData, 7);
    if (self->imgB != NULL) {
        address = AllocateBump(vram, self->imgB->bumpSize);
        BuildPaletteTexRegister(self->imgB, address);
        self->texWordU |= self->imgB->texWordBits;
        UsePacketBufferMemory(&packet.a, sizeof(packet.buf) / 16, packet.buf);
        StartPaletteUpload(self->imgB, address, &packet.a);
        DetachPacketBufferCopy(&packet.a, &self->paletteTagCount, NULL, &self->paletteTagData, 7);
    }
}

// Finds a key's glyph by binary search of the font's glyph table (sorted by key), or 0.
#ifdef VERSION_EU
// PAL: the key is a 16-bit character (US a byte).
FontGlyph* FindFontGlyph(Font* self, u16 key)
{
    s32 wideKey = key;
    s32 high = self->glyphCount - 1;
    s32 low = 0;
    FontGlyph* glyphs;

    if (high >= 0) {
        glyphs = self->glyphs;
        do {
            s32 mid = (high + low) / 2;
            FontGlyph* glyph = (FontGlyph*)(mid * sizeof(FontGlyph) + (s32)glyphs);
            s32 diff = wideKey - glyph->key;
            if (diff == 0) {
                return glyph;
            }
            if (diff > 0) {
                low = mid + 1;
            } else {
                high = mid - 1;
            }
        } while (high >= low);
    }
    return NULL;
}
#else
FontGlyph* FindFontGlyph(Font* self, u8 key)
{
    s32 low = 0;
    s32 high = self->glyphCount - 1;

    if (high >= 0) {
        do {
            s32 mid = (high + low) / 2;
            s32 offset = mid * sizeof(FontGlyph);
            FontGlyph* glyph = (FontGlyph*)(offset + (u32)self->glyphs);
            s32 diff = key - glyph->key;

            if (diff == 0) {
                return glyph;
            }
            if (diff > 0) {
                low = mid + 1;
            } else {
                high = mid - 1;
            }
        } while (!(high < low));
    }
    return NULL;
}
#endif

#ifdef VERSION_EU
// PAL's reader (pal_text_reader.h) reads a text of bytes or of 16-bit characters, and is set up in
// place of US's constructor on either, or on the text of an id.

// Sets a text reader up on a byte string: kind 0, the text, the default font, every color
// 0xFF808080 and the plain flag; then rewinds it.
PalTextReader::PalTextReader(u8* string, Font* font, s32 plainText) : kind(0)
{
    start = string;
    defaultFont = font;
    *(u32*)&inlineFontColor = TEXT_READER_START_COLOR;
    *(u32*)&defaultColor = TEXT_READER_START_COLOR;
    *(u32*)&baseColor = TEXT_READER_START_COLOR;
    *(u32*)&color = TEXT_READER_START_COLOR;
    plain = plainText;
    RewindTextReader(this);
}

// Sets a text reader up on a 16-bit string: kind 1, the text, the default font, every color
// 0xFF808080 and the plain flag; then rewinds it.
PalTextReader::PalTextReader(u16* string, Font* font, s32 plainText)
{
    kind = 1;
    start = (u8*)string;
    defaultFont = font;
    *(u32*)&inlineFontColor = TEXT_READER_START_COLOR;
    *(u32*)&defaultColor = TEXT_READER_START_COLOR;
    *(u32*)&baseColor = TEXT_READER_START_COLOR;
    *(u32*)&color = TEXT_READER_START_COLOR;
    plain = plainText;
    RewindTextReader(this);
}

// Sets a text reader up on the text of an id (GetTextTableEntry): kind 1, the default font, the
// plain flag and every color 0xFF808080; then rewinds it.
PalTextReader::PalTextReader(s32 id, Font* font, s32 plainText) : kind(1)
{
    start = (u8*)GetTextTableEntry(id);
    defaultFont = font;
    plain = plainText;
    *(u32*)&inlineFontColor = TEXT_READER_START_COLOR;
    *(u32*)&defaultColor = TEXT_READER_START_COLOR;
    *(u32*)&baseColor = TEXT_READER_START_COLOR;
    *(u32*)&color = TEXT_READER_START_COLOR;
    RewindTextReader(this);
}
#else
// Sets up a text reader on a string and a default font, with every color at the starting
// color, and rewinds it.
TextReader::TextReader(char* string, Font* font)
{
    start = string;
    defaultFont = font;
    inlineFontColorBits = TEXT_READER_START_COLOR;
    defaultColorBits = TEXT_READER_START_COLOR;
    baseColorBits = TEXT_READER_START_COLOR;
    colorBits = TEXT_READER_START_COLOR;
    RewindTextReader(this);
}
#endif

// Puts the reader back at the start of the text with the default font and default color.
#ifdef VERSION_EU
// PAL: the cursor goes back to the start for either kind of text, and the fields sit 4 to 8 bytes
// later (pal_text_reader.h).
void RewindTextReader(PalTextReader* self)
{
    if (self->kind == 0) {
        self->cur = self->start;
    } else if (self->kind == 1) {
        self->cur = self->start;
    }
    self->font = self->defaultFont;
    self->baseColor = self->defaultColor;
    self->color = self->baseColor;
    self->fontChanged = 0;
}
#else
void RewindTextReader(TextReader* self)
{
    self->cur = (char*)self->text;
    self->font = self->defaultFont;
    self->baseColor = self->defaultColor;
    self->color = self->baseColor;
    self->fontChanged = 0;
}
#endif

// Sets the reader's default color, which color codes in the text go back to, and the current
// color.
#ifdef VERSION_EU
// PAL: the default and current colors sit at 0xAC and 0xA4 (US 0xA4, 0x9C); copied as whole
// words, the layout's color may be unaligned.
void SetTextDefaultColor(PalTextReader* self, LayoutRgba* color)
{
    *(U32P*)&self->defaultColor = *(U32P*)color;
    *(U32P*)&self->color = *(U32P*)&self->defaultColor;
}
#else
void SetTextDefaultColor(TextReader* self, LayoutRgba* color)
{
    // Copied as whole words: the layout's color may be unaligned
    s32 word = ((U32P*)color)->v;
    ((U32P*)&self->defaultColor)->v = word;
    word = ((U32P*)&self->defaultColor)->v;
    ((U32P*)&self->color)->v = word;
}
#endif

#ifdef VERSION_EU
// PAL reads its reader's text through the functions below, in place of US's ReadTextChar, for
// either kind of text.

// The reader's position in characters: the bytes read for kind 0, half of them for kind 1, and 0
// for other kinds.
s32 GetTextReaderOffset(PalTextReader* self)
{
    switch (self->kind) {
    case 0:
        return self->cur - self->start;
    case 1:
        return (self->cur - self->start) >> 1;
    }
    return 0;
}

// The length of the reader's text in characters, by its kind; 0 for other kinds.
s32 GetTextReaderLength(PalTextReader* self)
{
    switch (self->kind) {
    case 0:
        return GetStringLength((const char*)self->start);
    case 1:
        return GetWideStringLength((const u16*)self->start);
    }
    return 0;
}

// The character i places from the reader's cursor: a byte for kind 0, a halfword for kind 1, 0
// otherwise.
s32 PeekTextReaderChar(PalTextReader* self, s32 i)
{
    switch (self->kind) {
    case 0:
        return self->cur[i];
    case 1:
        return ((u16*)self->cur)[i];
    }
    return 0;
}

// Only in PAL: stores a character at the reader's cursor, a byte or a halfword by the reader's kind.
void StoreTextReaderChar(PalTextReader* self, u16 ch)
{
    switch (self->kind) {
    case 0:
        *self->cur = (u8)ch;
        break;
    case 1:
        *(u16*)self->cur = ch;
        break;
    }
}

// Moves the reader's cursor n characters (n bytes for kind 0, 2n for kind 1) and returns it; any
// other kind returns 1.
u8* AdvanceTextReader(PalTextReader* self, s32 n)
{
    u8* cursor = (u8*)1;
    switch (self->kind) {
    case 0:
        cursor = self->cur += n;
        break;
    case 1:
        cursor = self->cur += n * 2;
        break;
    }
    return cursor;
}

// Skips n characters: AdvanceTextReader called as a function without a result, which
// ReadTextCharAnyWidth never reads.
static inline void SkipTextChars(PalTextReader* self, s32 n)
{
    ((void (*)(PalTextReader*, s32))AdvanceTextReader)(self, n);
}

// Reads the next character of a text, first applying the markup codes before it (~color, &font,
// ^size) unless the reader is plain.
s32 ReadTextCharAnyWidth(PalTextReader* self)
{
    // A plain reader takes every character as it is
    s32 done = self->plain;
    while (!done) {
        s32 ch = PeekTextReaderChar(self, 0);
        switch (ch) {
        // A color code: six hex digits, halved to the GS's range; "~." takes the default color
        // back, "~~" gives a '~', and an unfinished code resets the font and color and gives
        // the '~'
        case '~':
            if (PeekTextReaderChar(self, 1) == ch) {
                SkipTextChars(self, 1);
                done = 1;
            } else if (PeekTextReaderChar(self, 1) == '.') {
                self->baseColor = self->defaultColor;
                self->color = self->baseColor;
                SkipTextChars(self, 2);
            } else {
                s32 i = 1;
                u32 rgb = 0;
                s32 digit = PeekTextReaderChar(self, 1);
                while (digit != 0 && i < 7) {
                    if ((u16)(digit - '0') < 10) {
                        digit = digit - '0';
                    } else if ((u16)(digit - 'A') < 6) {
                        digit = digit - 'A' + 10;
                    } else if ((u16)(digit - 'a') < 6) {
                        digit = digit - 'a' + 10;
                    } else {
                        break;
                    }
                    rgb = rgb * 16 + digit;
                    i++;
                    digit = PeekTextReaderChar(self, i);
                }
                if (i >= 7) {
                    self->baseColor.r = (((rgb >> 16) & 0xFF) + 1) >> 1;
                    self->baseColor.g = (((rgb & 0xFF00) >> 8) + 1) >> 1;
                    self->baseColor.b = ((rgb & 0xFF) + 1) >> 1;
                    self->color = self->baseColor;
                    SkipTextChars(self, 7);
                } else {
                    self->font = self->defaultFont;
                    self->color = self->defaultColor;
                    done = 1;
                }
            }
            break;
        // A font change by a digit key, scaled to the default font's line height; "&." takes the
        // default font back, "&&" gives a '&', anything else gives the '&'
        case '&':
            if (PeekTextReaderChar(self, 1) == ch) {
                SkipTextChars(self, 1);
                done = 1;
            } else if (PeekTextReaderChar(self, 1) == '.') {
                self->font = self->defaultFont;
                self->color = self->baseColor;
                self->fontChanged = 1;
                SkipTextChars(self, 2);
            } else if (IsWideCharDigit(PeekTextReaderChar(self, 1))) {
                Font* found = FindFontByKeyChar(PeekTextReaderChar(self, 1));
                if (found) {
                    Font* own = &self->inlineFont;
                    CopyFont(found, own);
                    SkipTextChars(self, 2);
                    Font* defaultFont = self->defaultFont;
                    f32 ratio = ((f32)defaultFont->height * defaultFont->sy) / ((f32)own->height * own->sy);
                    self->inlineFont.sx *= ratio;
                    self->inlineFont.sy *= ratio;
                    self->font = own;
                    Rgba4 col = self->inlineFontColor;
                    col.a = self->color.a;
                    self->color = col;
                } else {
                    self->font = self->defaultFont;
                    self->color = self->defaultColor;
                    done = 1;
                }
                self->fontChanged = 1;
            } else {
                done = 1;
            }
            break;
        // A scale of d.d times the current one; "^." takes it back, "^^" gives a '^'
        case '^':
            if (PeekTextReaderChar(self, 1) == ch) {
                SkipTextChars(self, 1);
                done = 1;
            } else if (PeekTextReaderChar(self, 1) == '.') {
                PopFontScale(self->font);
                SkipTextChars(self, 2);
            } else if (IsWideCharDigit(PeekTextReaderChar(self, 1)) && IsWideCharDigit(PeekTextReaderChar(self, 2))) {
                s32 units = PeekTextReaderChar(self, 1);
                s32 tenths = PeekTextReaderChar(self, 2);
                f32 scale = (f32)(units - '0') + (f32)(tenths - '0') * 0.1f;
                PushFontScale(self->font, scale * self->font->sx, scale * self->font->sy);
                SkipTextChars(self, 3);
            } else {
                done = 1;
            }
            break;
        // Any other character is the result
        default:
            done = 1;
            break;
        }
    }
    s32 ch = PeekTextReaderChar(self, 0);
    SkipTextChars(self, 1);
    return ch;
}
#else
// A "~RRGGBB" color code's length: the '~' and six hex digits.
#define TEXT_COLOR_CODE_LENGTH 7

// Returns the next character of the text reader's string (0 at the end), handling inline codes on
// the way: "~RRGGBB" sets the color and "~." restores the default, "&k" (k a font escape key)
// and "&." change the font, "^dd" and "^." the scale, and "~~", "&&" and "^^" give the character.
s32 ReadTextChar(TextReader* self)
{
    s32 done = 0;
    s32 changed = 1;
    Font* inlineFont = &self->inlineFont;
    do {
        char* code = self->cur;
        switch (*code) {
        // A color code: six hex digits, halved to the GS's range; "~." takes the default color
        // back, "~~" gives a '~', and an unfinished code resets the font and color and gives
        // the '~'
        case '~':
            if (code[1] == '~') {
                self->cur = code + 1;
                done = 1;
            } else if (code[1] == '.') {
                self->baseColor = self->defaultColor;
                self->color = self->baseColor;
                self->cur += 2;
            } else {
                char* digit = code + 1;
                u32 rgb = 0;
                while (*digit != 0 && digit - self->cur < TEXT_COLOR_CODE_LENGTH) {
                    u32 ch = (u8)*digit;
                    u32 digitValue;
                    if (ch - '0' < 10)
                        digitValue = (s8)ch - '0';
                    else if (ch - 'A' < 6)
                        digitValue = (s8)ch - ('A' - 10);
                    else if (ch - 'a' < 6)
                        digitValue = (s8)ch - ('a' - 10);
                    else
                        break;
                    digit++;
                    rgb = (rgb << 4) + digitValue;
                }
                if (digit - self->cur >= TEXT_COLOR_CODE_LENGTH) {
                    self->baseColor.r = ((rgb >> 16) & 0xFF) + 1 >> 1;
                    self->baseColor.g = ((rgb & 0xFF00) >> 8) + 1 >> 1;
                    self->baseColor.b = (rgb & 0xFF) + 1 >> 1;
                    self->color = self->baseColor;
                    self->cur += TEXT_COLOR_CODE_LENGTH;
                } else {
                    self->font = self->defaultFont;
                    self->color = self->defaultColor;
                    done = 1;
                }
            }
            break;
        // A font change, by key character, scaled to the default font's line height; "&." takes
        // the default font back, "&&" gives a '&'
        case '&':
            if (code[1] == '&') {
                self->cur = code + 1;
                done = 1;
            } else if (code[1] == '.') {
                self->font = self->defaultFont;
                self->color = self->baseColor;
                self->fontChanged = changed;
                self->cur += 2;
            } else {
                Font* found = FindFontByKeyChar(code[1]);
                if (found != NULL) {
                    // Copy the font into the reader, scaled to the default font's line height,
                    // drawn in the inline font color at the current alpha
                    CopyFont(found, inlineFont);
                    self->cur += 2;
                    Font* defaultFont = self->defaultFont;
                    f32 ratio = ((f32)defaultFont->height * defaultFont->sy) /
                                ((f32)inlineFont->height * inlineFont->sy);
                    self->font = inlineFont;
                    u8 alpha = self->color.a;
                    self->inlineFont.sx *= ratio;
                    self->inlineFont.sy *= ratio;
                    Rgba4 color = self->inlineFontColor;
                    color.a = alpha;
                    self->color = color;
                    self->fontChanged = changed;
                } else {
                    self->font = self->defaultFont;
                    done = 1;
                    self->color = self->defaultColor;
                    self->fontChanged = changed;
                }
            }
            break;
        // A scale of d.d times the current one; "^." takes it back, "^^" gives a '^'
        case '^':
            if (code[1] == '^') {
                self->cur = code + 1;
                done = 1;
            } else if (code[1] == '.') {
                PopFontScale(self->font);
                self->cur += 2;
            } else {
                f32 scale = (f32)(code[1] - '0') + (f32)(code[2] - '0') * 0.1f;
                Font* font = self->font;
                PushFontScale(font, scale * font->sx, scale * font->sy);
                self->cur += 3;
            }
            break;
        // Any other character is the result
        default:
            done = 1;
            break;
        }
    } while (done == 0);
    char* end = self->cur;
    char result = *end;
    self->cur = end + 1;
    return result;
}
#endif

// The number of characters the reader returns for the text.
s32 CountTextChars(TextReader* self)
{
    s32 count = 0;
    RewindTextReader(self);
    while (ReadTextChar(self) != 0) {
        count++;
    }
    return count;
}

// Rewinds the reader and cuts the text after count characters (fewer at the end of the text), so
// that it shows only its start.
#ifdef VERSION_EU
// PAL: rewinds the reader, reads up to count characters (codes applied) and ends the text there
// with a PAL-only store that writes a byte or a halfword by the reader's kind.
void SeekTextReader(PalTextReader* self, s32 count)
{
    RewindTextReader(self);
    while (ReadTextCharAnyWidth(self) != 0) {
        if (count == 0) {
            break;
        }
        count--;
    }
    StoreTextReaderChar(self, 0);
}
#else
void SeekTextReader(TextReader* self, s32 count)
{
    RewindTextReader(self);
    for (;;) {
        if (ReadTextChar(self) == 0) {
            break;
        }
        if (count == 0) {
            break;
        }
        count--;
    }
    *self->cur = 0;
}
#endif

// The total width of the text on one line: the sum of every character's advance, newlines included.
#ifdef VERSION_EU
// PAL: the width of the reader's text, each character (codes applied) measured in the font it is
// drawn in.
f32 SumTextWidth(PalTextReader* self)
{
    f32 width = 0.0f;
    RewindTextReader(self);
    s32 ch;
    while ((ch = ReadTextCharAnyWidth(self)) != 0) {
        width += self->font->Width(ch);
    }
    return width;
}
#else
f32 SumTextWidth(TextReader* self)
{
    f32 width = 0.0f;
    RewindTextReader(self);
    s32 ch;
    while ((ch = ReadTextChar(self)) != 0) {
        width += self->font->Width(ch);
    }
    return width;
}
#endif

#ifdef VERSION_EU
// PAL lays a reader's text out in lines and draws it from them, in place of US's WrapTextLines,
// MeasureTextHeight, MeasureTextWidth, MeasureText and DrawAlignedText.

// Only in PAL: lays the reader's text out in lines no wider than the limit (0 for no limit),
// breaking after the last space or hyphen that fits, and records each line's start and width (less
// its trailing spaces), the widest line, the line count and the text's height, for
// DrawWrappedAlignedText. The newline label is shared by a newline in the text and by the two ways
// a line is broken.
void BreakTextIntoLines(PalTextReader* self, PalTextLines* layout, f32 limit)
{
    f32 width = 0.0f;
    f32 trail = width;
    FillMemory(layout, 0, sizeof(PalTextLines));
    PalTextLine* line = layout->lines;
    PalTextLine* end = layout->lines + 32;
    RewindTextReader(self);
    s32 c;
    // Measure each character; the spaces at the end of a line (trail) are kept out of its width
    while ((c = ReadTextCharAnyWidth(self)) != 0) {
        s32 pos = GetTextReaderOffset(self);
        f32 charWidth = self->font->Width(c);
        if (IsWideCharSpace(c) != 0) {
            if (c == '\n') {
            newline:
                // End the line: its width, the widest so far, and the next line's start
                if (line >= end) {
                    break;
                }
                if (width != 0.0f && trail != 0.0f) {
                    width -= trail;
                    trail = 0.0f;
                }
                line->width = width;
                line++;
                layout->width = width >? layout->width;
                width = 0.0f;
                if (line < end) {
                    line->start = pos + 1;
                }
                continue;
            }
            trail += charWidth;
            if (width != 0.0f) {
                width += charWidth;
            }
        } else {
            width += charWidth;
            trail = 0.0f;
        }
        // Past the limit: break after the last space or hyphen of the line
        if (limit == 0.0f || !(limit < width)) {
            continue;
        }
        if ((u32)layout->count >= 32) {
            break;
        }
        {
            charWidth = width - charWidth;
            f32 before = charWidth;
            s32 back = -1;
            for (;;) {
                if (pos + back < line->start) {
                    break;
                }
                s32 ch = PeekTextReaderChar(self, back - 1);
                if (ch == '\n') {
                    break;
                }
                if (IsWideCharSpace(ch) != 0 || ch == '-') {
                    width = charWidth;
                    if (IsWideCharSpace(ch) != 0) {
                        Font* spaceFont = self->font;
                        trail = (f32)spaceFont->advance * spaceFont->sx;
                    } else {
                        trail = 0.0f;
                    }
                    AdvanceTextReader(self, back);
                    pos = GetTextReaderOffset(self);
                    goto newline;
                }
                back--;
                charWidth -= self->font->Width(ch);
            }
            // None: break before the character that does not fit, unless it is the line's first
            if (!(0.0f < charWidth)) {
                continue;
            }
            AdvanceTextReader(self, -1);
            width = before;
            pos = GetTextReaderOffset(self);
            goto newline;
        }
    }
    if (line < end) {
        if (width != 0.0f && trail != 0.0f) {
            width -= trail;
        }
        line->width = width;
        line++;
        layout->width = width >? layout->width;
    }
    layout->limit = limit;
    s32 count = line - layout->lines;
    layout->count = count;
    Font* base = self->defaultFont;
    layout->height = (f32)count * ((f32)base->height * base->sy);
}

// Draws a reader's text word-wrapped and aligned inside PAL's layout, one character at a time
// through the font's virtual calls: the lines are the layout's record (BreakTextIntoLines), or one
// line of the whole text's width when it has none.
void DrawWrappedAlignedText(PalTextReader* self, TextBoxLayout* box, Vec4U* clip, PacketWriter* writer)
{
    PalTextLine single;
    PalTextLine* line;
    PalTextLine* end;
    s32 n;
    f32 x;
    f32 y;
    s32 lineStart = 1;
    s32 pending = 1;
    s32 ch;
    // The lines: the layout's record, or one line of the whole text (PAL's layout holds its line
    // record in the base's horizontalAlign word)
    PalTextLines* lineRecord = (PalTextLines*)box->horizontalAlign;
    if (lineRecord != NULL) {
        s32 count = lineRecord->count;
        line = lineRecord->lines;
        end = line + count;
        n = count;
    } else {
        single.start = 0;
        single.width = SumTextWidth(self);
        line = &single;
        end = &single + 1;
        n = 1;
    }
    // The first line's y from the vertical alignment
    if (box->verticalPlacement == TEXT_ALIGN_START) {
        y = box->y;
    } else {
        f32 textHeight = (f32)n * ((f32)self->defaultFont->height * self->defaultFont->sy);
        if (box->verticalPlacement == TEXT_ALIGN_END) {
            y = (box->y + box->h) - textHeight;
        } else {
            y = box->y + (box->h - textHeight) * 0.5f;
        }
    }
    LayoutRgba color = box->color;
    SetTextDefaultColor(self, &color);
    Font* started = NULL;
    s32 alignEnd = TEXT_ALIGN_END;
    // Draw each character: at each recorded line start move down a line and start at x from the
    // horizontal alignment of the line's width, skipping the spaces that begin it
    RewindTextReader(self);
    while ((ch = ReadTextCharAnyWidth(self)) != 0) {
        s32 pos = GetTextReaderOffset(self);
        if (lineStart == 0) {
            if (line < end && pos >= line->start) {
                lineStart = 1;
                pending = 1;
                y += (f32)self->defaultFont->height * self->defaultFont->sy;
            }
        }
        if (lineStart != 0) {
            if (box->verticalAlign == TEXT_ALIGN_START) {
                x = box->x;
            } else if (box->verticalAlign == alignEnd) {
                x = (box->x + box->w) - line->width;
            } else {
                x = box->x + (box->w - line->width) * 0.5f;
            }
            line++;
            lineStart = 0;
        }
        if (started == NULL) {
            self->font->Begin(clip, writer);
            started = self->font;
        } else if (self->fontChanged != 0) {
            self->font->Flush(writer);
            self->fontChanged = 0;
        }
        if (pending != 0) {
            if (IsWideCharSpace(ch) != 0) {
                continue;
            }
        }
        pending = 0;
        u32 drawColor = *(u32*)&self->color;
        x += self->font->Draw(x, y, ch, drawColor, writer);
    }
    self->font->End(clip, writer);
}
#else
// The same line wrap as WrapFontString for a text reader (which handles inline codes): breaks at
// the last space or tab before the limit and returns the number of lines.
s32 WrapTextLines(TextReader* self, f32 limit)
{
    s32 lines = 1;
    f32 width = 0.0f;
    RewindTextReader(self);
    s32 ch;
    while ((ch = ReadTextChar(self)) != 0) {
        if (ch == '\n') {
            width = 0.0f;
            lines++;
        } else {
            width += self->font->Width(ch);
        }
        // Past the limit: break at the last space or tab of the line, or here when it has none
        if (limit != 0.0f && limit < width) {
            s8* scan = (s8*)self->cur - 1;
            while (scan >= (s8*)self->start) {
                if (*scan == '\n') {
                    break;
                }
                if (*scan == ' ' || *scan == '\t') {
                    width = 0.0f;
                    self->cur = (char*)scan + 1;
                    lines++;
                    *scan = '\n';
                    break;
                }
                scan--;
            }
            if (width != 0.0f) {
                *self->cur = '\n';
                lines++;
                width = 0.0f;
            }
        }
    }
    return lines;
}

// The height of the text wrapped to a width limit: line height of the default font times its scale
// times the number of lines.
f32 MeasureTextHeight(TextReader* self, f32 limit)
{
    Font* font = self->defaultFont;
    f32 lineHeight = (f32)font->height * font->sy;
    s32 lines = WrapTextLines(self, limit);
    return lineHeight * (f32)lines;
}

// The width of the widest line of the text (lines end at a newline): the sum of each character's
// advance from its font, characters read through the reader so font changes in the text count.
f32 MeasureTextWidth(TextReader* self)
{
    f32 best = 0.0f;
    RewindTextReader(self);
    f32 width = 0.0f;
    s32 ch;
    while ((ch = ReadTextChar(self)) != 0) {
        if (ch == '\n') {
            best = (width >? best);
            width = 0.0f;
        } else {
            width += self->font->Width(ch);
        }
    }
    best = (width >? best);
    return best;
}

// Wraps the text to the limit and writes its width and its height (lines times the line height of
// the default font, scaled) through the out pointers (each only when not null).
void MeasureText(TextReader* self, f32 limit, f32* outWidth, f32* outHeight)
{
    s32 lines = WrapTextLines(self, limit);
    f32 width = MeasureTextWidth(self);
    f32 lineHeight = (f32)self->defaultFont->height * self->defaultFont->sy;
    f32 height = (f32)lines * lineHeight;
    if (outWidth != NULL) {
        *outWidth = width;
    }
    if (outHeight != NULL) {
        *outHeight = height;
    }
}

// Draws the text of a reader in a layout: it first measures each line's width, then positions the
// lines from the layout's alignment (start, center or end horizontally and vertically) and draws
// each character with its font and color.
void DrawAlignedText(TextReader* self, TextBoxLayout* layout, Vec4U* clip, PacketWriter* writer)
{
    f32 lineWidths[64];
    LayoutRgba color;
    s32 atLineStart = 1;
    s32 lastLine = 0;
    f32 top;
    f32 left;
    s32 ch;
    // First pass: each line's width
    FillMemory(lineWidths, 0, sizeof(lineWidths));
    RewindTextReader(self);
    while ((ch = ReadTextChar(self)) != 0) {
        if (ch == '\n') {
            lastLine++;
        } else {
            lineWidths[lastLine] += self->font->Width(ch);
        }
    }
    // The first line's top from the vertical alignment
    s32 verticalAlign = layout->verticalAlign;
    if (verticalAlign == TEXT_ALIGN_START) {
        top = layout->y;
    } else {
        f32 textHeight = (f32)(lastLine + 1) * ((f32)self->defaultFont->height * self->defaultFont->sy);
        if (verticalAlign == TEXT_ALIGN_END)
            top = (layout->y + layout->h) - textHeight;
        else
            top = layout->y + (layout->h - textHeight) * 0.5f;
    }
    // Second pass: draw, starting each line from the horizontal alignment of its width; a font
    // change in the text sets the new font's texture before its characters
    color = layout->color;
    SetTextDefaultColor(self, &color);
    Font* started = NULL;
    RewindTextReader(self);
    f32* lineWidthCursor = lineWidths;
    s32 drawnCh;
    while ((drawnCh = ReadTextChar(self)) != 0) {
        if (drawnCh == '\n') {
            atLineStart = 1;
            lineWidthCursor++;
            top += (f32)self->defaultFont->height * self->defaultFont->sy;
            continue;
        }
        if (atLineStart) {
            if (layout->horizontalAlign == TEXT_ALIGN_START) {
                left = layout->x;
            } else {
                f32 lineWidth = *lineWidthCursor;
                if (layout->horizontalAlign == TEXT_ALIGN_END)
                    left = (layout->x + layout->w) - lineWidth;
                else
                    left = layout->x + (layout->w - lineWidth) * 0.5f;
            }
            atLineStart = 0;
        }
        if (started == NULL) {
            self->font->Begin(clip, writer);
            started = self->font;
        } else if (self->fontChanged != 0) {
            self->font->Flush(writer);
            self->fontChanged = 0;
        }
        left += self->font->Draw(left, top, drawnCh, self->colorBits, writer);
    }
    self->font->End(clip, writer);
}
#endif

// The video memory the fonts' images go to, in GS blocks [inference: below the area
// texture_upload.cpp's g_bumpAllocator starts at].
#define FONT_VRAM_START 0x1400
#define FONT_VRAM_LIMIT 0x1E00

// Uploads the images of every loaded font, one after another in the fonts' video memory.
void UploadAllFontImages(void)
{
    BumpAllocator allocator;
    InitBumpAllocator(&allocator, FONT_VRAM_START, FONT_VRAM_LIMIT);
    for (s32 i = 0; i < g_fontCount; i++) {
        UploadFontImages(&g_fontRecords[i], &allocator);
    }
}

LINKER_REMNANT(func_0015E678);

// The file's .data, 0x262250 to 0x262280.
// The key that follows '&' in a text for each font id (g_fonts' index): font 0, the default font
// (g_defaultFont), by '0'; font 1, the buttons' and sticks' glyphs ("&2X&." draws Cross), by '2';
// font 2, the counters' and the frames' font ("&1%d" in a count), by '1'; fonts 3 and 4, which lend
// a glyph another font lacks ("&3k&." a key), by '3' and '4'.
s8 g_fontEscapeKeys[8] = "02134";
#ifdef VERSION_EU
// PAL: the escape keys are followed by their full-width forms, data only PAL has (FindFontByKeyChar
// matches a key against either form; PAL's UpdatePauseMenu at 0x195010 reads key 1's), which moves
// the rest of the file's .data 12 bytes on.
u16 g_fontEscapeWideKeys[6] = { 0xFF10, 0xFF12, 0xFF11, 0xFF13, 0xFF14, 0 };
#endif
s32 g_glyphUOffset = -8;
s32 g_glyphVOffset = -8;
s32 g_fontCount = 0;           // the fonts loaded (UploadAllFontImages)
Font* g_fontRecords = NULL;       // the array of g_fontCount fonts
Font* g_fonts[5] = {NULL};        // the fonts by id (FONT_SLOT_COUNT)
Font* g_defaultFont = NULL;
