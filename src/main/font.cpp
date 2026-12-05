// SPDX-License-Identifier: CC0-1.0
// The fonts and text, 0x15C178 to 0x15E6A8 (its .rodata from 0x24A220, its .data from
// 0x262250): the font registry, measuring, wrapping and drawing strings, the font's GCC vtables
// (g_fontMethods, the font's and its abstract base's), glyph drawing and frames, loading and
// image upload, and the text reader with its colour, font and scale codes. Its .rodata is its two
// vtables, which GCC 2.95 writes after a file's literals and jump tables (docs/AGENT_WORKFLOW.md,
// "Finding and proving a file"): they end the range's .rodata at 0x24A2D0, consistent with this
// file but not proving its start. Its edges are cut by role only, from the object cycler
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
#include "functions/pooled_object.h"
#include "functions/texture_upload.h"
#include "functions/game_progress.h"
#include "vtable_entry.h"
#include "font_frame.h"
#include "gs_registers.h"
#include "bump_allocator.h"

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

// The screen's geometry. The game lays the screen out in units, 640 across and 492.8 down; the GS
// draws it into a 640 by 224 field whose top left corner is at (1728, 1936) of the GS's
// coordinate space, in 12.4 fixed point (16 to a pixel). binocucom.cpp's ScreenToGs is the same.
#define FONT_SCREEN_WIDTH 640.0f
#define FONT_SCREEN_HEIGHT 492.80002f
#define FONT_GS_FIELD_LEFT 1728.0f
#define FONT_GS_FIELD_TOP 1936.0f
#define FONT_GS_LINES_PER_UNIT 0.45454547f       // 224 lines / 492.8 units
#define FONT_GS_SUBPIXELS 16.0f
// The whole 640 by 224 field, as the scissor rectangle a text draw restores.
#define FONT_FULL_SCISSOR GS_SCISSOR(0, 639, 0, 223)

// The GS state a glyph is drawn with: the alpha test always fails and writes the colour only
// (so text never writes depth), blended over what is behind, the texture filtered and clamped.
#define FONT_DEFAULT_TEST GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS)
#define FONT_TEX1 GS_TEX1_FILTER(GS_FILTER_LINEAR, GS_FILTER_LINEAR)
#define FONT_CLAMP GS_CLAMP(GS_WRAP_CLAMP, GS_WRAP_CLAMP)
#define FONT_SPRITE_PRIM (GS_PRIM_SPRITE | GS_PRIM_TEXTURED | GS_PRIM_BLEND | GS_PRIM_ANTIALIAS | GS_PRIM_UV)
#define FONT_STRIP_PRIM (GS_PRIM_TRIANGLE_STRIP | GS_PRIM_TEXTURED | GS_PRIM_BLEND | GS_PRIM_ANTIALIAS | GS_PRIM_UV)
// A glyph sprite's register list: its colour, then a UV and a position for each of two corners.
#define FONT_SPRITE_REGS GIF_REGS5(GIF_REG_RGBAQ, GIF_REG_UV, GIF_REG_XYZF2, GIF_REG_UV, GIF_REG_XYZF2)
// A turned glyph's register list: its colour, then a UV and a position for each of four corners.
#define FONT_STRIP_REGS GIF_REGS9(GIF_REG_RGBAQ, GIF_REG_UV, GIF_REG_XYZF2, GIF_REG_UV, GIF_REG_XYZF2, \
                                  GIF_REG_UV, GIF_REG_XYZF2, GIF_REG_UV, GIF_REG_XYZF2)

// A point of the screen in the GS's fixed-point coordinates.
struct FontScreenToGs {
    static s32 X(f32 x)
    {
        return (s32)((x + FONT_GS_FIELD_LEFT) * FONT_GS_SUBPIXELS);
    }

    static s32 Y(f32 y)
    {
        return (s32)((y * FONT_GS_LINES_PER_UNIT + FONT_GS_FIELD_TOP) * FONT_GS_SUBPIXELS);
    }
};

// A layout colour (0xAABBGGRR, alpha 0 to 255) as the GS's RGBAQ wants it: the alpha halved,
// rounding up, to the GS's 0 to 128 range.
static inline u32 FontColorToGs(u32 color)
{
    return (color & 0xFFFFFF) | ((((color >> 24) + 1) & 0x1FE) << 23);
}

// Whether a rectangle from (left, top) to (right, bottom) touches the screen. (A macro: the same
// test as an inline function, returning s32 or bool, changes retail's branches.)
#define FONT_IS_ON_SCREEN(left, top, right, bottom) \
    (0.0f <= (right) && (left) <= FONT_SCREEN_WIDTH && 0.0f <= (bottom) && (top) <= FONT_SCREEN_HEIGHT)

void CopyFont(Font*, Font*);
void RewindTextReader(TextReader* self);
FontGlyph* FindFontGlyph(Font* self, u8 key);
void SetFontClipRect(Font* unused, Vec4U* rect, PacketWriter* writer);
s32 AddFontImagesToFrame(Font* self, void* writer);
s32 WrapFontString(Font* self, u8* text, f32 limit);
void func_0015E678(void);
void SetTextDefaultColor(TextReader* self, LayoutRgba* color);
Font* FindFontByKeyChar(s32 keyChar);
void PopFontScale(Font* font);
void PushFontScale(Font* font, f32 scaleX, f32 scaleY);
void DrawFontQuad(Font* self, u32 color, f32 x0, f32 y0, f32 x1, f32 y1,
                   f32 u0, f32 v0, f32 u1, f32 v1, PacketWriter* writer);
// The font table names this one; PAL's own definition takes the key as a u16.
void DrawFontGlyphTurned(Font* self, s8 key, u32 color, PacketWriter* writer, f32 x, f32 y);
extern "C" void HandleAbstractCall();

// A character's glyph, the character passed as the signed char retail's callers sign-extend
// (FindFontGlyph itself takes it unsigned).
static inline FontGlyph* FindGlyphForChar(Font* self, s8 key)
{
    return ((FontGlyph* (*)(Font*, s8))FindFontGlyph)(self, key);
}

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
    g_defaultFont = 0;
}

// True when the id is not -1 and a font is registered under it.
s32 IsFontLoaded(s32 id)
{
    if (id == -1 || g_fonts[id] == 0) {
        return 0;
    }
    return 1;
}

// The font registered under an id, the default font when none is, 0 for -1.
Font* GetFontById(s32 id)
{
    if (id == -1) {
        return 0;
    }
    Font* font = g_fonts[id];
    if (font != 0) {
        return font;
    }
    return g_defaultFont;
}

// Looks a character up in the table of the font escape keys and returns the font of the same
// slot, or 0; the text reader uses it for its "&" font changes.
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
    return 0;
}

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

// Slot 4 of the font: limits drawing (the GS's scissor) to the rectangle rect (x, y, width,
// height, in screen units, y converted to the field's lines); does nothing for a null rectangle.
void SetFontClipRect(Font* unused, Vec4U* rect, PacketWriter* writer)
{
    if (rect != 0) {
        s32 right = (s32)(rect->x + rect->z) - 1;
        s32 bottom = (s32)((rect->y + rect->w) * FONT_GS_LINES_PER_UNIT) - 1;
        s32 top = (s32)(rect->y * FONT_GS_LINES_PER_UNIT);
        s32 left = (s32)rect->x;
        BeginGifTag(writer, 0, 1, GIF_REG_AD);
        AddGifRegisterWrite(writer, GS_SCISSOR_1, GS_SCISSOR(left, right, top, bottom));
    }
}

// Slot 7 of the font: ends a text draw by restoring the full-screen scissor when a clip
// rectangle was set.
void ResetFontClipRect(Font* unused, Vec4U* clip, PacketWriter* writer)
{
    if (clip != 0) {
        BeginGifTag(writer, 0, 1, GIF_REG_AD);
        AddGifRegisterWrite(writer, GS_SCISSOR_1, FONT_FULL_SCISSOR);
    }
}

// The width of a string in this font (the sum of its characters' advances); 0 for a null string.
f32 MeasureFontString(Font* self, const char* text)
{
    f32 width;
    const char* cursor;
    if (text == 0) {
        return 0.0f;
    }
    cursor = text;
    width = 0.0f;
    while (*cursor != 0) {
        width = width + self->Width(*cursor++);
    }
    return width;
}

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

LINKER_REMNANT(func_0015C630);

// Draws a string with a font in a layout rectangle: begins the draw (with the clip), finds the
// first line's y from the vertical alignment, and for each line finds x from the horizontal
// alignment (start, centre or end) and draws the characters, advancing by each glyph's width.
// A newline moves down one line height.
void DrawFontString(Font* self, const char* text, TextBoxLayout* layout, Vec4U* clip, PacketWriter* writer)
{
    const char* cursor;
    const char* next;
    s32 atLineStart = 1;
    f32 penX;
    f32 penY;
    self->Begin(clip, writer);
    // The first line's y: the top, or the text's height (one line per newline) up from the bottom
    // or centred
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
    // Draw each line, starting it at x from the horizontal alignment of its own width. (The half
    // and the alignment held in locals here is retail's register use; the constants written in
    // place load them elsewhere.)
    for (cursor = text; *cursor != 0; cursor = next) {
        f32 half = 0.5f;
        s32 alignEnd = TEXT_ALIGN_END;
        char ch = *(const u8*)cursor;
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
                    if (layout->horizontalAlign == alignEnd) {
                        penX = (layout->x + layout->w) - lineWidth;
                    } else {
                        penX = layout->x + (layout->w - lineWidth) * half;
                    }
                }
                atLineStart = 0;
            }
            penX += self->Draw(penX, penY, *cursor, layout->color.value, writer);
        }
    }
    self->End(clip, writer);
}

// Pushes the font's current scale and makes the new one the first pushed scale times scaleX and
// scaleY. (Retail saves sx in both halves of the entry, so a pop gives back sx for sy too.)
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

// Slot 1 of the font: allocates a copy of the font with its scales multiplied by scaleX and scaleY.
Font* CloneFont(Font* font, f32 scaleX, f32 scaleY)
{
    Font* copy = (Font*)AllocateObjectMemory(sizeof(Font));
    copy->vt = (const FontVt*)&g_fontMethods;
    CopyFont(font, copy);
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

// Slot 2 of the font: true when the font has a glyph for the key.
s32 HasFontGlyph(Font* self, s32 key)
{
    return FindGlyphForChar(self, (s8)key) != 0;
}

// Slot 3 of the font: the advance of one character: its glyph's width plus 1 times the scale, or
// the default advance when it has no glyph.
f32 GetFontCharWidth(Font* self, s8 key)
{
    FontGlyph* glyph = FindGlyphForChar(self, key);
    return glyph == 0 ? self->sx * (f32)self->advance : (f32)(glyph->w + 1) * self->sx;
}

// Adds the font's image and palette transfers to the packet unless this frame already has them
// (tracked by the font's mask bit); returns whether it added them.
s32 AddFontImagesToFrame(Font* self, void* writer)
{
    s32 added = (g_buildFrame->flags & self->mask) == 0;
    if (added != 0) {
        CloseDmaTag((PacketWriter*)writer);
        AddDmaRefTag((PacketWriter*)writer, self->imageTagCount, self->imageTagData);
        AddDmaRefTag((PacketWriter*)writer, self->imgA->blockCount, self->imgA->data);
        if (self->imgB != 0) {
            AddDmaRefTag((PacketWriter*)writer, self->paletteTagCount, self->paletteTagData);
            AddDmaRefTag((PacketWriter*)writer, self->imgB->blockCount, self->imgB->data);
        }
        BeginDmaTag((PacketWriter*)writer);
        g_buildFrame->flags |= self->mask;
    }
    return added;
}

// Slot 4 of the font: starts a text draw: sets the clip rectangle, adds the font's images if
// needed (waiting for their upload), and writes the GS state (alpha test, blending, texture,
// filtering, clamping, sprites) and the register list of the glyph sprites that follow.
void BeginFontDraw(Font* self, Vec4U* clip, void* writer)
{
    SetFontClipRect(self, clip, (PacketWriter*)writer);
    s32 uploaded = AddFontImagesToFrame(self, writer);
    BeginGifTag((PacketWriter*)writer, 6, 1, GIF_REG_AD);
    if (uploaded != 0) {
        AddGifRegisterWrite((PacketWriter*)writer, GS_TEXFLUSH, 0);
    }
    s64 test = FONT_DEFAULT_TEST;
    if (self->useTestWord != 0) {
        test = self->testWord;
    }
    AddGifRegisterWrite((PacketWriter*)writer, GS_TEST_1, test);
    AddGifRegisterWrite((PacketWriter*)writer, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRegisterWrite((PacketWriter*)writer, GS_TEX0_1, self->texWord);
    AddGifRegisterWrite((PacketWriter*)writer, GS_TEX1_1, FONT_TEX1);
    AddGifRegisterWrite((PacketWriter*)writer, GS_CLAMP_1, FONT_CLAMP);
    AddGifRegisterWrite((PacketWriter*)writer, GS_PRIM, FONT_SPRITE_PRIM);
    BeginGifRegListTag((PacketWriter*)writer, 5, FONT_SPRITE_REGS);
}

// Slot 5 of the font: when the text reader switches font in the middle of a draw, adds the new
// font's images if needed and points the GS at its texture before the sprites go on.
void BeginFontGlyphPacket(Font* self, void* writer)
{
    s32 uploaded = AddFontImagesToFrame(self, writer);
    BeginGifTag((PacketWriter*)writer, 6, 1, GIF_REG_AD);
    if (uploaded != 0) {
        AddGifRegisterWrite((PacketWriter*)writer, GS_TEXFLUSH, 0);
    }
    AddGifRegisterWrite((PacketWriter*)writer, GS_TEX0_1, self->texWord);
    AddGifRegisterWrite((PacketWriter*)writer, GS_PRIM, FONT_SPRITE_PRIM);
    BeginGifRegListTag((PacketWriter*)writer, 5, FONT_SPRITE_REGS);
}

// Slot 6 of the font: writes one glyph's sprite (its colour, then the UV and position of its top
// left and bottom right corners) at x, y with the font's scale and the colour, when it is on the
// screen. Returns the advance (glyph width plus 1, or the font's default advance for a missing
// glyph, times the scale).
f32 DrawFontGlyph(f32 x, f32 y, Font* self, s8 key, u32 color, PacketWriter* writer)
{
    FontGlyph* glyph = FindGlyphForChar(self, key);
    if (glyph != 0) {
        s32 texHeight = FontTextureHeight(self);
        f32 drawHeight = (f32)self->height * self->sy;
        f32 drawWidth = (f32)glyph->w * self->sx;
        f32 right = x + drawWidth;
        f32 bottom = y + drawHeight;
        if (FONT_IS_ON_SCREEN(x, y, right, bottom)) {
            AddGifRegListFloat(writer, FontColorToGs(color), 0.0f);
            AddGifUvRegListEntry(writer, GS_TEXEL(glyph->u), GS_TEXEL(texHeight - glyph->v));
            AddGifXyzfRegListEntry(writer, FontScreenToGs::X(x), FontScreenToGs::Y(y), self->drawZ, 0);
            AddGifUvRegListEntry(writer, GS_TEXEL(glyph->u + glyph->w),
                                 GS_TEXEL(texHeight - (glyph->v + self->height)));
            AddGifXyzfRegListEntry(writer, FontScreenToGs::X(right), FontScreenToGs::Y(bottom), self->drawZ, 0);
        }
        return (f32)(glyph->w + 1) * self->sx;
    }
    return (f32)self->advance * self->sx;
}

// Slot 8 of the font: draws one glyph turned a quarter turn (its width runs up the screen and its
// height across) at x, y with the colour, when it is on the screen, as a packet of its own: the
// font's images when not yet in this frame, the GS state and a textured four-corner strip.
void DrawFontGlyphTurned(Font* self, s8 key, u32 color, PacketWriter* writer, f32 x, f32 y)
{
    FontGlyph* glyph = FindGlyphForChar(self, key);
    if (glyph != 0) {
        s32 texHeight = FontTextureHeight(self);
        f32 drawHeight = (f32)self->height * self->sy;
        f32 drawWidth = (f32)glyph->w * self->sx;
        f32 right = x + drawHeight;
        f32 bottom = y + drawWidth;
        if (FONT_IS_ON_SCREEN(x, y, right, bottom)) {
            // The texture's corners, moved by half a texel (g_glyphUOffset, g_glyphVOffset)
            s32 u0 = GS_TEXEL(glyph->u) + g_glyphUOffset;
            s32 v0 = GS_TEXEL(texHeight - glyph->v) + g_glyphVOffset;
            s32 u1 = GS_TEXEL(glyph->u + glyph->w) + g_glyphUOffset;
            s32 v1 = GS_TEXEL(texHeight - (glyph->v + self->height)) + g_glyphVOffset;
            // The GS state of BeginFontDraw, but a triangle strip
            s32 uploaded = AddFontImagesToFrame(self, writer);
            BeginGifTag(writer, 6, 1, GIF_REG_AD);
            if (uploaded != 0) {
                AddGifRegisterWrite(writer, GS_TEXFLUSH, (u64)0);
            }
            u64 test = FONT_DEFAULT_TEST;
            if (self->useTestWord != 0) {
                test = self->testWord;
            }
            AddGifRegisterWrite(writer, GS_TEST_1, (u64)test);
            AddGifRegisterWrite(writer, GS_ALPHA_1, (u64)GS_ALPHA_NORMAL);
            AddGifRegisterWrite(writer, GS_TEX0_1, (u64)self->texWordU);
            AddGifRegisterWrite(writer, GS_TEX1_1, (u64)FONT_TEX1);
            AddGifRegisterWrite(writer, GS_CLAMP_1, (u64)FONT_CLAMP);
            AddGifRegisterWrite(writer, GS_PRIM, (u64)FONT_STRIP_PRIM);
            // The four corners: the glyph's width runs up the screen from its bottom, its height
            // across
            BeginGifRegListTag(writer, 9, FONT_STRIP_REGS);
            AddGifRegListFloat(writer, FontColorToGs(color), 0.0f);
            AddGifUvRegListEntry(writer, u0, v0);
            s32 gsLeft = FontScreenToGs::X(x);
            s32 gsBottom = FontScreenToGs::Y(bottom);
            AddGifXyzfRegListEntry(writer, gsLeft, gsBottom, self->drawZ, 0);
            AddGifUvRegListEntry(writer, u1, v0);
            s32 gsTop = FontScreenToGs::Y(y);
            AddGifXyzfRegListEntry(writer, gsLeft, gsTop, self->drawZ, 0);
            AddGifUvRegListEntry(writer, u0, v1);
            s32 gsRight = FontScreenToGs::X(right);
            AddGifXyzfRegListEntry(writer, gsRight, gsBottom, self->drawZ, 0);
            AddGifUvRegListEntry(writer, u1, v1);
            AddGifXyzfRegListEntry(writer, gsRight, gsTop, self->drawZ, 0);
            self->End(0, &g_gsPacketWriter);
        }
    }
}

// Writes one sprite of a frame: the colour, then the texture area u0, v0 to u1, v1 (in texels)
// on the screen rectangle from x0, y0 to x1, y1.
void DrawFontQuad(Font* self, u32 color, f32 x0, f32 y0, f32 x1, f32 y1,
                   f32 u0, f32 v0, f32 u1, f32 v1, PacketWriter* writer)
{
    color = FontColorToGs(color);
    AddGifRegListFloat(writer, color, 0.0f);
    AddGifUvRegListEntry(writer, (s32)(u0 * FONT_GS_SUBPIXELS), (s32)(v0 * FONT_GS_SUBPIXELS));
    AddGifXyzfRegListEntry(writer, FontScreenToGs::X(x0), FontScreenToGs::Y(y0), self->drawZ, 0);
    AddGifUvRegListEntry(writer, (s32)(u1 * FONT_GS_SUBPIXELS), (s32)(v1 * FONT_GS_SUBPIXELS));
    AddGifXyzfRegListEntry(writer, FontScreenToGs::X(x1), FontScreenToGs::Y(y1), self->drawZ, 0);
}

// Slot 9 of the font: draws a text frame (a border cut from one font glyph, FrameStyle) around
// the layout's rectangle with the style's padding and scale: the glyph's texture rectangle is cut
// at its middle into corners and edges, drawn as nine sprites around and over the rectangle.
void DrawFontFrame(Font* self, FrameStyle* style, TextBoxLayout* layout, PacketWriter* writer)
{
    FontGlyph* glyph = FindGlyphForChar(self, style->glyph);
    if (glyph != 0) {
        PushFontScale(style->font, style->scaleX, style->scaleY);
        // The frame's grid: x0 to x3 and y0 to y3 are the outer and inner edges of its corners,
        // the padding outside the layout's rectangle; u0 to u2 and v0 to v2 cut the glyph's
        // texture at its middle
        f32 top = layout->y;
        f32 scaleX = self->sx;
        f32 left = layout->x;
        s32 uRight = glyph->u + glyph->w;
        f32 x2 = left + layout->w + style->paddingX * scaleX;
        f32 cornerWidth = (f32)glyph->w * scaleX;
        f32 x1 = left - style->paddingX * scaleX;
        s32 texHeight = FontTextureHeight(self);
        s32 height = self->height;
        f32 scaleY = self->sy;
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
        self->Begin(0, writer);
        f32 v2 = (f32)vBottom;
        f32 u2 = (f32)uRight;
        // The four corners, then the top, bottom, left and right edges and the middle, each
        // stretched from the glyph's middle texels
        DrawFontQuad(self, style->color, x0, y0, x1, y1, u0, v0, u1, v1, writer);
        DrawFontQuad(self, style->color, x2, y0, x3, y1, u1, v0, u2, v1, writer);
        DrawFontQuad(self, style->color, x0, y2, x1, y3, u0, v1, u1, v2, writer);
        DrawFontQuad(self, style->color, x2, y2, x3, y3, u1, v1, u2, v2, writer);
        DrawFontQuad(self, style->color, x1, y0, x2, y1, u1, v0, u1, v1, writer);
        DrawFontQuad(self, style->color, x1, y2, x2, y3, u1, v1, u1, v2, writer);
        DrawFontQuad(self, style->color, x0, y1, x1, y2, u0, v1, u1, v1, writer);
        DrawFontQuad(self, style->color, x2, y1, x3, y2, u1, v1, u2, v1, writer);
        DrawFontQuad(self, style->color, x1, y1, x2, y2, u1, v1, u1, v1, writer);
        PopFontScale(style->font);
        self->End(0, writer);
    }
}

extern const VtableEntry g_fontMethods[22] = {{0, 0}, {0, (void (*)())CloneFont}, {0, (void (*)())HasFontGlyph}, {0, (void (*)())GetFontCharWidth}, {0, (void (*)())BeginFontDraw}, {0, (void (*)())BeginFontGlyphPacket}, {0, (void (*)())DrawFontGlyph}, {0, (void (*)())ResetFontClipRect}, {0, (void (*)())(void (*)(Font*, s8, u32, PacketWriter*, f32, f32))DrawFontGlyphTurned}, {0, (void (*)())DrawFontFrame}, {0, 0}, {0, 0}, {0, HandleAbstractCall}, {0, HandleAbstractCall}, {0, HandleAbstractCall}, {0, (void (*)())SetFontClipRect}, {0, HandleAbstractCall}, {0, HandleAbstractCall}, {0, (void (*)())ResetFontClipRect}, {0, HandleAbstractCall}, {0, HandleAbstractCall}, {0, 0}};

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
    void* palette;
    if (header.paletteIndex != FONT_NO_PALETTE) {
        palette = &g_imageRecordsB[header.paletteIndex];
    } else {
        palette = 0;
    }
    font->imgB = (PaletteRecord*)palette;
    s32 glyphCount = header.glyphCount;
    s32 headerB4 = header.b4, advance = header.advance, height = header.height; f32 scale = header.scale;
    font->f00 = headerB4;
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
void UploadFontImages(Font* self, void* vramCursor)
{
    FontUploadFrame packet;
    s32 address;

    (void)InitGifPacket(&packet.a);
    ImageRecord* image = self->imgA;
    address = AllocateBump((s32*)vramCursor, image->bumpSize);
    BuildImageTexRegister(self->imgA, address);
    self->texWordU = self->imgA->texWord;
    UsePacketBufferMemory(&packet.a, sizeof(packet.buf) / 16, packet.buf);
    StartImageUpload(self->imgA, address, &packet.a);
    DetachPacketBufferCopy(&packet.a, &self->imageTagCount, 0, &self->imageTagData, 7);
    if (self->imgB != 0) {
        address = AllocateBump((s32*)vramCursor, self->imgB->bumpSize);
        BuildPaletteTexRegister(self->imgB, address);
        u64 texWord = self->texWordU;
        texWord |= self->imgB->texWordBits;
        self->texWordU = texWord;
        UsePacketBufferMemory(&packet.a, sizeof(packet.buf) / 16, packet.buf);
        StartPaletteUpload(self->imgB, address, &packet.a);
        DetachPacketBufferCopy(&packet.a, &self->paletteTagCount, 0, &self->paletteTagData, 7);
    }
}

// Finds a key's glyph by binary search of the font's glyph table (sorted by key), or 0. The
// element's address is written offset + (u32)glyphs, the form retail's code has (&glyphs[mid]
// and glyphs + mid change it).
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
    return 0;
}

// The colour a text reader starts with: opaque, every channel at half intensity (the GS's 1.0).
#define TEXT_READER_START_COLOR 0xFF808080

// Sets up a text reader on a string and a default font, with every colour at the starting
// colour, and rewinds it.
TextReader* InitTextReader(TextReader* self, char* text, Font* font)
{
    self->inlineFont.vt = (const FontVt*)&g_fontMethods;
    self->start = text;
    self->defaultFont = font;
    self->inlineFontColorBits = TEXT_READER_START_COLOR;
    self->defaultColorBits = TEXT_READER_START_COLOR;
    self->baseColorBits = TEXT_READER_START_COLOR;
    self->colorBits = TEXT_READER_START_COLOR;
    RewindTextReader(self);
    return self;
}

// Puts the reader back at the start of the text with the default font and default colour.
void RewindTextReader(TextReader* self)
{
    self->cur = (char*)self->text;
    self->font = self->defaultFont;
    self->baseColor = self->defaultColor;
    self->color = self->baseColor;
    self->fontChanged = 0;
}

// Sets the reader's default colour, which colour codes in the text go back to, and the current
// colour.
void SetTextDefaultColor(TextReader* self, LayoutRgba* color)
{
    // Copied as words through U32P: the u32 fields (defaultColorBits = color->value) change
    // retail's loads and stores
    s32 word = ((U32P*)color)->v;
    ((U32P*)&self->defaultColor)->v = word;
    word = ((U32P*)&self->defaultColor)->v;
    ((U32P*)&self->color)->v = word;
}

// A "~RRGGBB" colour code's length: the '~' and six hex digits.
#define TEXT_COLOR_CODE_LENGTH 7

// Returns the next character of the text reader's string (0 at the end), handling inline codes on
// the way: "~RRGGBB" sets the colour and "~." restores the default, "&k" (k a font escape key)
// and "&." change the font, "^dd" and "^." the scale, and "~~", "&&" and "^^" give the character.
s32 ReadTextChar(TextReader* self)
{
    s32 done = 0;
    // (The 1 held in a local is retail's register use for the fontChanged stores.)
    s32 changed = 1;
    Font* inlineFont = &self->inlineFont;
    do {
        char* code = self->cur;
        switch (*code) {
        // A colour code: six hex digits, halved to the GS's range; "~." takes the default colour
        // back, "~~" gives a '~', and an unfinished code resets the font and colour and gives
        // the '~'
        case '~':
            if (code[1] == '~') {
                self->cur = (char*)code + 1;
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
                self->cur = (char*)code + 1;
                done = 1;
            } else if (code[1] == '.') {
                self->font = self->defaultFont;
                self->color = self->baseColor;
                self->fontChanged = changed;
                self->cur += 2;
            } else {
                Font* found = FindFontByKeyChar(code[1]);
                if (found != 0) {
                    // Copy the font into the reader, scaled to the default font's line height,
                    // drawn in the inline font colour at the current alpha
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
                self->cur = (char*)code + 1;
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

// The number of characters the reader returns for the text.
s32 CountTextChars(void* self)
{
    s32 count = 0;
    RewindTextReader((TextReader*)self);
    while (ReadTextChar((TextReader*)self) != 0) {
        count++;
    }
    return count;
}

// Rewinds the reader and cuts the text after count characters (fewer at the end of the text), so
// that it shows only its start.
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

// The total width of the text on one line: the sum of every character's advance, newlines included.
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
    f32 width = best;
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
    if (outWidth != 0) {
        *outWidth = width;
    }
    if (outHeight != 0) {
        *outHeight = height;
    }
}

// Draws the text of a reader in a layout: it first measures each line's width, then positions the
// lines from the layout's alignment (start, centre or end horizontally and vertically) and draws
// each character with its font and colour.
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
    s32 verticalAlign = (s32)layout->verticalAlign;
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
    // change in the text sets the new font's texture before its characters. (The half in a local
    // and the pass's own character variable are retail's register use: 0.5f written in place,
    // or ch reused, change the code.)
    color = layout->color;
    SetTextDefaultColor(self, &color);
    Font* started = 0;
    f32 half = 0.5f;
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
                    left = layout->x + (layout->w - lineWidth) * half;
            }
            atLineStart = 0;
        }
        if (started == 0) {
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

// The file's .data, 0x262250 to 0x262280, in retail's order.
s8 g_fontEscapeKeys[8] = "02134";
s32 g_glyphUOffset = -8;
s32 g_glyphVOffset = -8;
// size: s32 (lw/sw), 4-byte label
s32 g_fontCount = 0;
// size: pointer to array allocated by new Ent[g_fontCount] (lw/sw), 4-byte label
Font* g_fontRecords = 0;
// size: loop bound 5, stride 4 in FindFontByKeyChar
Font* g_fonts[5] = {0};
// size: s32 (lw/sw), 4-byte label
Font* g_defaultFont = 0;
