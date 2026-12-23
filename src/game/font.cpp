// SPDX-License-Identifier: CC0-1.0
// Fonts and text: the loaded fonts, the methods of a font (font.h), the text reader that acts on the
// codes in a text (text_reader.h), and measuring, wrapping and drawing texts.
#include "common.h"
#include "shapes.h"
#include "base_object.h"
#include "packet_writer.h"
#include "font.h"
#include "glyph_char.h"
#include "render_frame.h"
#include "text_reader.h"
#include "text_box_layout.h"
#include "functions/buffered_stream.h"
#include "functions/heap.h"
#include "functions/packet_writer.h"
#include "functions/texture_upload.h"
#include "functions/game_progress.h"
#include "functions/material.h"
#include "functions/font.h"
#include "functions/memory_set.h"
#include "functions/render_frame.h"
#include "font_frame.h"
#include "gs_registers.h"
#include "bump_allocator.h"
#include "screen_to_gs.h"
#include "scalar_math.h"
#ifdef VERSION_EU
#include "pal_text_reader.h"
#include "pal_text_lines.h"
#include "functions/text_format.h"
#include "functions/world.h"
#endif

// What a font's data starts with; its glyphs follow.
struct FontHeader {
    u16 imageIndex;         // in g_images
    u16 paletteIndex;       // in g_palettes, or FONT_NO_PALETTE
    u8 emWidth;             // the widths and the height, as in FontBase
    u8 spaceWidth;
    u8 height;
    u8 id;                  // a FontId
    f32 scale;
    u16 glyphCount;
};

#define FONT_NO_PALETTE 0xFFFF

// The scissor rectangle of the whole screen.
#define FONT_FULL_SCISSOR GS_SCISSOR(0, 639, 0, GS_FIELD_HEIGHT - 1)

// The GS state a glyph is drawn with: over everything, leaving the depth as it was, its texture
// filtered and clamped.
#define FONT_DEFAULT_TEST GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS)
#define FONT_TEX1 GS_TEX1_FILTER(GS_FILTER_LINEAR, GS_FILTER_LINEAR)
#define FONT_CLAMP GS_CLAMP(GS_WRAP_CLAMP, GS_WRAP_CLAMP)
#define FONT_SPRITE_PRIM (GS_PRIM_SPRITE | GS_PRIM_TEXTURED | GS_PRIM_BLEND | GS_PRIM_ANTIALIAS | GS_PRIM_UV)
#define FONT_STRIP_PRIM (GS_PRIM_TRIANGLE_STRIP | GS_PRIM_TEXTURED | GS_PRIM_BLEND | GS_PRIM_ANTIALIAS | GS_PRIM_UV)
// The registers of a glyph's sprite: its color, then a texture position and a place for two corners.
#define FONT_SPRITE_REGS GIF_REGS5(GIF_REG_RGBAQ, GIF_REG_UV, GIF_REG_XYZF2, GIF_REG_UV, GIF_REG_XYZF2)
// The registers of a turned glyph's strip: the same for four corners.
#define FONT_STRIP_REGS GIF_REGS9(GIF_REG_RGBAQ, GIF_REG_UV, GIF_REG_XYZF2, GIF_REG_UV, GIF_REG_XYZF2, \
                                  GIF_REG_UV, GIF_REG_XYZF2, GIF_REG_UV, GIF_REG_XYZF2)

// The color a text reader starts with: opaque, untinted (0x80 is the GS's 1.0).
#define TEXT_READER_START_COLOR 0xFF808080
// The lengths of a "~RRGGBB" color code and of a "^dd" scale code.
#define TEXT_COLOR_CODE_LENGTH 7
#define TEXT_SCALE_CODE_LENGTH 3

// Returns a color for the GS: its alpha is halved, rounding up, from 0 to 255 to the GS's 0 to 128.
static inline u32 FontColorToGs(u32 color)
{
    return (color & 0xFFFFFF) | ((((color >> 24) + 1) & 0x1FE) << 23);
}

// Whether a rectangle from (left, top) to (right, bottom) touches the screen.
#define FONT_IS_ON_SCREEN(left, top, right, bottom) \
    ((right) >= 0.0f && (left) <= SCREEN_WIDTH && (bottom) >= 0.0f && (top) <= SCREEN_HEIGHT)

// Returns the height in texels of the font's texture: TEX0's TH field (bits 30 to 33) is its log2.
static inline s32 FontTextureHeight(Font* self)
{
    s32 log2Height = (s32)((self->texWord >> 30) & 0xF);
    return 1 << log2Height;
}

// A texel coordinate in the GS's 12.4 fixed point.
#define GS_TEXEL(texel) ((texel) << 4)

// Starts without a default font, at start-up; a level's fonts bring one.
void ClearDefaultFont(void)
{
    g_defaultFont = NULL;
}

// Returns whether the level has the font of an id; there is none for FONT_ID_NONE.
s32 IsFontLoaded(s32 id)
{
    if (id == FONT_ID_NONE || !g_fonts[id]) {
        return 0;
    }
    return 1;
}

// Returns the font of an id, or the default font if the level has none for it; null for FONT_ID_NONE.
Font* GetFontById(s32 id)
{
    if (id == FONT_ID_NONE) {
        return NULL;
    }
    Font* font = g_fonts[id];
    if (font) {
        return font;
    }
    return g_defaultFont;
}

// Returns the font a text's '&' code names by its key, or null.
#ifdef VERSION_EU
Font* FindFontByKeyChar(s32 keyChar)
{
    u16 key = (u16)keyChar;
    s32 id = 0;
    while (id < FONT_SLOT_COUNT && key != (u8)g_fontEscapeKeys[id] && key != g_fontEscapeWideKeys[id]) {
        id++;
    }
    if (id < FONT_SLOT_COUNT) {
        return g_fonts[id];
    }
    return NULL;
}
#else
Font* FindFontByKeyChar(s32 keyChar)
{
    s8 key = (s8)keyChar;
    s32 id = 0;
    while (id < FONT_SLOT_COUNT && key != g_fontEscapeKeys[id]) {
        id++;
    }
    if (id < FONT_SLOT_COUNT) {
        return g_fonts[id];
    }
    return NULL;
}
#endif

// Copies a font's metrics, its pushed scales and how it is drawn.
void CopyFontMetrics(Font* src, Font* dst)
{
    dst->emWidth = src->emWidth;
    dst->spaceWidth = src->spaceWidth;
    dst->height = src->height;
    dst->sx = src->sx;
    dst->sy = src->sy;
    dst->depth = src->depth;
    CopyMemory(dst->stack, src->stack, src->depth * sizeof(FontScale));
    dst->useTestWord = src->useTestWord;
    dst->testWord = src->testWord;
    dst->drawZ = src->drawZ;
}

void FontBase::Begin(Vec4U* clip, GifWriter* writer)
{
    if (clip) {
        s32 right = (s32)(clip->x + clip->z) - 1;
        s32 bottom = (s32)((clip->y + clip->w) * GS_LINES_PER_UNIT) - 1;
        s32 top = (s32)(clip->y * GS_LINES_PER_UNIT);
        s32 left = (s32)clip->x;
        BeginGifTag(writer, 0, 1, GIF_REG_AD);
        AddGifRegisterWrite(writer, GS_SCISSOR_1, GS_SCISSOR(left, right, top, bottom));
    }
}

void FontBase::End(Vec4U* clip, GifWriter* writer)
{
    if (clip) {
        BeginGifTag(writer, 0, 1, GIF_REG_AD);
        AddGifRegisterWrite(writer, GS_SCISSOR_1, FONT_FULL_SCISSOR);
    }
}

// Returns the width of a string on one line; 0 for null.
f32 MeasureFontString(Font* self, const char* text)
{
    if (!text) {
        return 0.0f;
    }
    const GlyphChar* cursor = (const GlyphChar*)text;
    f32 width = 0.0f;
    while (*cursor != 0) {
        f32 charWidth = self->Width(*cursor);
        cursor++;
        width += charWidth;
    }
    return width;
}

#ifndef VERSION_EU
// Wraps a string to a width and returns its height.
f32 MeasureFontStringHeight(Font* self, char* text, f32 width)
{
    f32 lineHeight = (f32)self->height * self->sy;
    s32 lines = WrapFontString(self, text, width);
    return lineHeight * (f32)lines;
}

// Wraps a string in place, writing a newline over the last space or tab that fits in the limit. Returns the
// number of lines. A limit of 0 only counts them.
// Bug: in a word wider than the limit the newline takes the place of the character that passes it.
s32 WrapFontString(Font* self, char* text, f32 limit)
{
    s32 lines = 1;
    char* cursor = text;
    f32 lineWidth = 0.0f;
    while (*cursor != 0) {
        s32 ch = *cursor;
        if (ch == '\n') {
            lineWidth = 0.0f;
            lines++;
        } else {
            lineWidth += self->Width(ch);
        }
        if (limit != 0.0f && limit < lineWidth) {
            char* scan = cursor;
            while (scan >= text) {
                char prev = *scan;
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

// Draws a string in a layout's rectangle, a line for each newline in it, aligned as the layout says.
#ifdef VERSION_EU
void DrawFontString(Font* self, const char* text, TextBoxLayout* layout, Vec4U* clip, GifWriter* writer)
{
    f32 penX;
    f32 penY;
    s32 atLineStart = 1;
    self->Begin(clip, writer);
    if (layout->verticalAlign == TEXT_ALIGN_START) {
        penY = layout->y;
    } else {
        f32 textHeight = (f32)self->height * self->sy;
        const u8* scan = (const u8*)text;
        while (*scan != 0) {
            if (*scan++ == '\n') {
                textHeight += (f32)self->height * self->sy;
            }
        }
        if (layout->verticalAlign == TEXT_ALIGN_END) {
            penY = (layout->y + layout->h) - textHeight;
        } else {
            penY = layout->y + (layout->h - textHeight) * 0.5f;
        }
    }
    const u8* cursor = (const u8*)text;
    s32 byte;
    for (; (byte = *cursor) != 0; cursor++) {
        u8 ch = byte;
        if (ch == '\n') {
            penY += (f32)self->height * self->sy;
            atLineStart = 1;
        } else {
            if (atLineStart) {
                if (layout->horizontalAlign == TEXT_ALIGN_START) {
                    penX = layout->x;
                } else {
                    const u8* scan = cursor;
                    f32 lineWidth = 0.0f;
                    if (ch != 0 && ch != '\n') {
                        do {
                            lineWidth += self->Width(*scan++);
                        } while (*scan != 0 && *scan != '\n');
                    }
                    if (layout->horizontalAlign == TEXT_ALIGN_END) {
                        penX = (layout->x + layout->w) - lineWidth;
                    } else {
                        penX = layout->x + (layout->w - lineWidth) * 0.5f;
                    }
                }
                atLineStart = 0;
            }
            penX += self->Draw(penX, penY, *cursor, layout->color.word, writer);
        }
    }
    self->End(clip, writer);
}
#else
void DrawFontString(Font* self, const char* text, TextBoxLayout* layout, Vec4U* clip, GifWriter* writer)
{
    f32 penX;
    f32 penY;
    s32 atLineStart = 1;
    self->Begin(clip, writer);
    if (layout->verticalAlign == TEXT_ALIGN_START) {
        penY = layout->y;
    } else {
        f32 textHeight = (f32)self->height * self->sy;
        const GlyphChar* scan = (const GlyphChar*)text;
        while (*scan != 0) {
            if (*scan++ == '\n') {
                textHeight += (f32)self->height * self->sy;
            }
        }
        if (layout->verticalAlign == TEXT_ALIGN_END) {
            penY = (layout->y + layout->h) - textHeight;
        } else {
            penY = layout->y + (layout->h - textHeight) * 0.5f;
        }
    }
    const GlyphChar* cursor = (const GlyphChar*)text;
    for (; *cursor != 0; cursor++) {
        s32 ch = *cursor;
        if (ch == '\n') {
            penY += (f32)self->height * self->sy;
            atLineStart = 1;
        } else {
            if (atLineStart) {
                if (layout->horizontalAlign == TEXT_ALIGN_START) {
                    penX = layout->x;
                } else {
                    f32 lineWidth = 0.0f;
                    for (const GlyphChar* scan = cursor; *scan != 0 && *scan != '\n'; scan++) {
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
            penX += self->Draw(penX, penY, *cursor, layout->color.word, writer);
        }
    }
    self->End(clip, writer);
}
#endif

// Pushes the font's scale and sets a new one: the first scale pushed times scaleX and scaleY.
// Bug: sx is pushed for both, so a font whose two scales differ does not get its sy back.
void PushFontScale(Font* font, f32 scaleX, f32 scaleY)
{
    FontScale* saved = &font->stack[font->depth++];
    saved->x = font->sx;
    saved->y = font->sx;
    font->sx = font->stack[0].x * scaleX;
    font->sy = font->stack[0].y * scaleY;
}

// Goes back to the scale before the last PushFontScale.
void PopFontScale(Font* font)
{
    FontScale* saved = &font->stack[--font->depth];
    font->sx = saved->x;
    font->sy = saved->y;
}

Font* Font::Clone(f32 scaleX, f32 scaleY)
{
    Font* copy = new Font;
    CopyFont(this, copy);
    copy->sx *= scaleX;
    copy->sy *= scaleY;
    return copy;
}

// Makes a font a copy of another, sharing its images and glyphs.
void CopyFont(Font* src, Font* dst)
{
    CopyFontMetrics(src, dst);
    dst->id = src->id;
    dst->image = src->image;
    dst->palette = src->palette;
    dst->texWord = src->texWord;
    dst->imagePacketQwc = src->imagePacketQwc;
    dst->imagePacket = src->imagePacket;
    dst->palettePacketQwc = src->palettePacketQwc;
    dst->palettePacket = src->palettePacket;
    dst->glyphCount = src->glyphCount;
    dst->glyphs = src->glyphs;
    dst->uploadMask = src->uploadMask;
}

s32 Font::Has(s32 key)
{
    return FindFontGlyph(this, key) != NULL;
}

// Returns a glyph's width with a texel of space after it, or a space's width without a glyph.
f32 Font::Width(s32 key)
{
    FontGlyph* glyph = FindFontGlyph(this, key);
    return !glyph ? (f32)spaceWidth * sx : (f32)(glyph->w + 1) * sx;
}

// Uploads the font's image and palette, unless something drawn earlier in the frame has. Returns whether
// it did.
s32 AddFontImagesToFrame(Font* self, GifWriter* writer)
{
    s32 added = (g_buildFrame->uploadedFonts & self->uploadMask) == 0;
    if (added) {
        CloseDmaTag(writer);
        AddDmaRefTag(writer, self->imagePacketQwc, self->imagePacket);
        AddDmaRefTag(writer, self->image->blockCount, self->image->data);
        if (self->palette) {
            AddDmaRefTag(writer, self->palettePacketQwc, self->palettePacket);
            AddDmaRefTag(writer, self->palette->blockCount, self->palette->data);
        }
        BeginDmaTag(writer);
        g_buildFrame->uploadedFonts |= self->uploadMask;
    }
    return added;
}

// Uploads the font's images if needed and sets the GS up to draw its glyphs as a kind of primitive.
static inline void SetFontDrawState(Font* font, GifWriter* writer, u64 prim)
{
    s32 uploaded = AddFontImagesToFrame(font, writer);
    BeginGifTag(writer, GS_PRIM_SPRITE, 1, GIF_REG_AD);
    if (uploaded) {
        AddGifRegisterWrite(writer, GS_TEXFLUSH, 0);
    }
    AddGifRegisterWrite(writer, GS_TEST_1, font->useTestWord ? font->testWord : FONT_DEFAULT_TEST);
    AddGifRegisterWrite(writer, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRegisterWrite(writer, GS_TEX0_1, font->texWord);
    AddGifRegisterWrite(writer, GS_TEX1_1, FONT_TEX1);
    AddGifRegisterWrite(writer, GS_CLAMP_1, FONT_CLAMP);
    AddGifRegisterWrite(writer, GS_PRIM, prim);
}

void Font::Begin(Vec4U* clip, GifWriter* writer)
{
    FontBase::Begin(clip, writer);
    SetFontDrawState(this, writer, FONT_SPRITE_PRIM);
    BeginGifRegListTag(writer, 5, FONT_SPRITE_REGS);
}

void Font::Flush(GifWriter* writer)
{
    s32 uploaded = AddFontImagesToFrame(this, writer);
    BeginGifTag(writer, GS_PRIM_SPRITE, 1, GIF_REG_AD);
    if (uploaded) {
        AddGifRegisterWrite(writer, GS_TEXFLUSH, 0);
    }
    AddGifRegisterWrite(writer, GS_TEX0_1, texWord);
    AddGifRegisterWrite(writer, GS_PRIM, FONT_SPRITE_PRIM);
    BeginGifRegListTag(writer, 5, FONT_SPRITE_REGS);
}

f32 Font::Draw(f32 x, f32 y, s32 key, u32 color, GifWriter* writer)
{
    FontGlyph* glyph = FindFontGlyph(this, key);
    if (glyph) {
        s32 texHeight = FontTextureHeight(this);
        f32 drawHeight = (f32)height * sy;
        f32 drawWidth = (f32)glyph->w * sx;
        f32 right = x + drawWidth;
        f32 bottom = y + drawHeight;
        if (FONT_IS_ON_SCREEN(x, y, right, bottom)) {
            AddGifRgbaqRegListEntry(writer, FontColorToGs(color), 0.0f);
            AddGifUvRegListEntry(writer, GS_TEXEL(glyph->u), GS_TEXEL(texHeight - glyph->v));
            AddGifXyzfRegListEntry(writer, ScreenToGs::X(x), ScreenToGs::Y(y), drawZ, 0);
            AddGifUvRegListEntry(writer, GS_TEXEL(glyph->u + glyph->w),
                                 GS_TEXEL(texHeight - (glyph->v + height)));
            AddGifXyzfRegListEntry(writer, ScreenToGs::X(right), ScreenToGs::Y(bottom), drawZ, 0);
        }
        return (f32)(glyph->w + 1) * sx;
    }
    return (f32)spaceWidth * sx;
}

// Turned, the character's width runs up the screen and its height across it.
void Font::DrawTurned(f32 x, f32 y, s32 key, u32 color, GifWriter* writer)
{
    FontGlyph* glyph = FindFontGlyph(this, key);
    if (glyph) {
        s32 texHeight = FontTextureHeight(this);
        f32 drawHeight = (f32)height * sy;
        f32 drawWidth = (f32)glyph->w * sx;
        f32 right = x + drawHeight;
        f32 bottom = y + drawWidth;
        if (FONT_IS_ON_SCREEN(x, y, right, bottom)) {
            s32 u0 = GS_TEXEL(glyph->u) + g_glyphUOffset;
            s32 v0 = GS_TEXEL(texHeight - glyph->v) + g_glyphVOffset;
            s32 u1 = GS_TEXEL(glyph->u + glyph->w) + g_glyphUOffset;
            s32 v1 = GS_TEXEL(texHeight - (glyph->v + height)) + g_glyphVOffset;
            SetFontDrawState(this, writer, FONT_STRIP_PRIM);
            BeginGifRegListTag(writer, 9, FONT_STRIP_REGS);
            AddGifRgbaqRegListEntry(writer, FontColorToGs(color), 0.0f);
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

// Draws a part of a frame: a rectangle of the font's image, in texels, on a rectangle of the screen.
void DrawFontQuad(Font* self, u32 color, f32 x0, f32 y0, f32 x1, f32 y1,
                  f32 u0, f32 v0, f32 u1, f32 v1, GifWriter* writer)
{
    AddGifRgbaqRegListEntry(writer, FontColorToGs(color), 0.0f);
    AddGifUvRegListEntry(writer, (s32)(u0 * GS_SUBPIXELS), (s32)(v0 * GS_SUBPIXELS));
    AddGifXyzfRegListEntry(writer, ScreenToGs::X(x0), ScreenToGs::Y(y0), self->drawZ, 0);
    AddGifUvRegListEntry(writer, (s32)(u1 * GS_SUBPIXELS), (s32)(v1 * GS_SUBPIXELS));
    AddGifXyzfRegListEntry(writer, ScreenToGs::X(x1), ScreenToGs::Y(y1), self->drawZ, 0);
}

// The frame is a glyph whose quarters are the corners. The layout's rectangle, grown by the style's
// padding, is where they meet; the glyph's middle lines are stretched into the edges between them and its
// middle over the inside.
void Font::DrawFrame(FrameStyle* style, TextBoxLayout* layout, GifWriter* writer)
{
    FontGlyph* glyph = FindFontGlyph(this, style->glyph);
    if (glyph) {
        PushFontScale(style->font, style->scaleX, style->scaleY);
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
        // The corners, the edges and the inside
        DrawFontQuad(this, style->color.word, x0, y0, x1, y1, u0, v0, u1, v1, writer);
        DrawFontQuad(this, style->color.word, x2, y0, x3, y1, u1, v0, u2, v1, writer);
        DrawFontQuad(this, style->color.word, x0, y2, x1, y3, u0, v1, u1, v2, writer);
        DrawFontQuad(this, style->color.word, x2, y2, x3, y3, u1, v1, u2, v2, writer);
        DrawFontQuad(this, style->color.word, x1, y0, x2, y1, u1, v0, u1, v1, writer);
        DrawFontQuad(this, style->color.word, x1, y2, x2, y3, u1, v1, u1, v2, writer);
        DrawFontQuad(this, style->color.word, x0, y1, x1, y2, u0, v1, u1, v1, writer);
        DrawFontQuad(this, style->color.word, x2, y1, x3, y2, u1, v1, u2, v1, writer);
        DrawFontQuad(this, style->color.word, x1, y1, x2, y2, u1, v1, u1, v1, writer);
        PopFontScale(style->font);
        End(NULL, writer);
    }
}

// Loads a font from a level's data: its header and glyphs.
void LoadFont(Font* font, BufferedStream* stream)
{
    FontHeader header;
    ReadStreamBytes(stream, sizeof(FontHeader), &header);
    font->id = header.id;
    g_fonts[font->id] = font;
    font->image = &g_images[header.imageIndex];
    font->palette = header.paletteIndex != FONT_NO_PALETTE ? &g_palettes[header.paletteIndex] : NULL;
    font->emWidth = header.emWidth;
    font->spaceWidth = header.spaceWidth;
    font->height = header.height;
    font->sy = font->sx = header.scale;
    font->glyphCount = header.glyphCount;
    font->glyphs = (FontGlyph*)AllocateFrontMemory(font->glyphCount * sizeof(FontGlyph));
    ReadStreamBytes(stream, font->glyphCount * sizeof(FontGlyph), font->glyphs);
}

// Places the font's image and palette in video memory, and builds the packets that upload them for
// AddFontImagesToFrame.
void UploadFontImages(Font* self, BumpAllocator* vram)
{
    GifWriter packet;
    Quad16 memory[16];

    s32 address = AllocateBump(vram, self->image->bumpSize);
    BuildImageTexRegister(self->image, address);
    self->texWord = self->image->texWord;
    UsePacketBufferMemory(&packet, ARRAY_COUNT(memory), memory);
    StartImageUpload(self->image, address, &packet);
    DetachPacketBufferCopy(&packet, &self->imagePacketQwc, NULL, &self->imagePacket, PACKET_MEMORY_TEXTURE);
    if (self->palette) {
        address = AllocateBump(vram, self->palette->bumpSize);
        BuildPaletteTexRegister(self->palette, address);
        self->texWord |= self->palette->texWord;
        UsePacketBufferMemory(&packet, ARRAY_COUNT(memory), memory);
        StartPaletteUpload(self->palette, address, &packet);
        DetachPacketBufferCopy(&packet, &self->palettePacketQwc, NULL, &self->palettePacket,
                               PACKET_MEMORY_TEXTURE);
    }
}

// Returns the glyph of a character, or null. The search is binary: the glyphs are sorted by character.
FontGlyph* FindFontGlyph(Font* self, GlyphKey key)
{
#ifdef VERSION_EU
    s32 code = key;
#else
    s32 code = (u8)key;
#endif
    s32 low = 0;
    s32 high = self->glyphCount - 1;
    while (high >= low) {
        s32 mid = (high + low) / 2;
        FontGlyph* glyph = (FontGlyph*)(mid * sizeof(FontGlyph) + (u32)self->glyphs);
        s32 diff = code - glyph->key;
        if (diff == 0) {
            return glyph;
        }
        if (diff > 0) {
            low = mid + 1;
        } else {
            high = mid - 1;
        }
    }
    return NULL;
}

#ifdef VERSION_EU
PalTextReader::PalTextReader(u8* string, Font* font, s32 plainText) : kind(PAL_TEXT_KIND_BYTES)
{
    start = string;
    defaultFont = font;
    inlineFontColor.word = TEXT_READER_START_COLOR;
    defaultColor.word = TEXT_READER_START_COLOR;
    baseColor.word = TEXT_READER_START_COLOR;
    color.word = TEXT_READER_START_COLOR;
    plain = plainText;
    RewindTextReader(this);
}

PalTextReader::PalTextReader(u16* string, Font* font, s32 plainText)
{
    kind = PAL_TEXT_KIND_WIDE;
    start = (u8*)string;
    defaultFont = font;
    inlineFontColor.word = TEXT_READER_START_COLOR;
    defaultColor.word = TEXT_READER_START_COLOR;
    baseColor.word = TEXT_READER_START_COLOR;
    color.word = TEXT_READER_START_COLOR;
    plain = plainText;
    RewindTextReader(this);
}

PalTextReader::PalTextReader(s32 id, Font* font, s32 plainText) : kind(PAL_TEXT_KIND_WIDE)
{
    start = (u8*)GetTextTableEntry(id);
    defaultFont = font;
    plain = plainText;
    inlineFontColor.word = TEXT_READER_START_COLOR;
    defaultColor.word = TEXT_READER_START_COLOR;
    baseColor.word = TEXT_READER_START_COLOR;
    color.word = TEXT_READER_START_COLOR;
    RewindTextReader(this);
}
#else
TextReader::TextReader(char* string, Font* font)
{
    text = string;
    defaultFont = font;
    inlineFontColor.word = TEXT_READER_START_COLOR;
    defaultColor.word = TEXT_READER_START_COLOR;
    baseColor.word = TEXT_READER_START_COLOR;
    color.word = TEXT_READER_START_COLOR;
    RewindTextReader(this);
}
#endif

// Goes back to the text's start, with the default font and color.
void RewindTextReader(GameTextReader* self)
{
#ifdef VERSION_EU
    if (self->kind == PAL_TEXT_KIND_BYTES) {
        self->cur = self->start;
    } else if (self->kind == PAL_TEXT_KIND_WIDE) {
        self->cur = self->start;
    }
#else
    self->cur = self->text;
#endif
    self->font = self->defaultFont;
    self->baseColor = self->defaultColor;
    self->color = self->baseColor;
    self->fontChanged = 0;
}

// Sets the color a text begins with and "~." goes back to.
void SetTextDefaultColor(GameTextReader* self, const Rgba* color)
{
    self->defaultColor = *color;
    self->color = self->defaultColor;
}

#ifdef VERSION_EU
// Returns how many characters into its text the reader is.
s32 GetTextReaderOffset(PalTextReader* self)
{
    switch (self->kind) {
    case PAL_TEXT_KIND_BYTES:
        return self->cur - self->start;
    case PAL_TEXT_KIND_WIDE:
        return (self->cur - self->start) >> 1;
    }
    return 0;
}

// Returns the length of the reader's text in characters, codes included.
s32 GetTextReaderLength(PalTextReader* self)
{
    switch (self->kind) {
    case PAL_TEXT_KIND_BYTES:
        return GetStringLength((const char*)self->start);
    case PAL_TEXT_KIND_WIDE:
        return GetWideStringLength((const u16*)self->start);
    }
    return 0;
}

// Returns the character i places from the reader's next one.
s32 PeekTextReaderChar(PalTextReader* self, s32 i)
{
    switch (self->kind) {
    case PAL_TEXT_KIND_BYTES:
        return self->cur[i];
    case PAL_TEXT_KIND_WIDE:
        return ((u16*)self->cur)[i];
    }
    return 0;
}

// Overwrites the reader's next character.
void StoreTextReaderChar(PalTextReader* self, u16 ch)
{
    switch (self->kind) {
    case PAL_TEXT_KIND_BYTES:
        *self->cur = (u8)ch;
        break;
    case PAL_TEXT_KIND_WIDE:
        *(u16*)self->cur = ch;
        break;
    }
}

// Moves the reader n characters on, or back when n is negative, and returns where it is then.
u8* AdvanceTextReader(PalTextReader* self, s32 n)
{
    u8* cursor = (u8*)1;
    switch (self->kind) {
    case PAL_TEXT_KIND_BYTES:
        cursor = self->cur += n;
        break;
    case PAL_TEXT_KIND_WIDE:
        cursor = self->cur += n * 2;
        break;
    }
    return cursor;
}

// AdvanceTextReader where the place it returns is not wanted.
static inline void SkipTextChars(PalTextReader* self, s32 n)
{
    ((void (*)(PalTextReader*, s32))AdvanceTextReader)(self, n);
}

// Reads the next character, acting on the codes before it (text_reader.h), and returns it, 0 at the text's
// end.
s32 ReadTextCharAnyWidth(PalTextReader* self)
{
    s32 done = self->plain;
    while (!done) {
        s32 ch = PeekTextReaderChar(self, 0);
        switch (ch) {
        // An unfinished color code goes back to the default font and color, and its '~' is drawn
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
                while (digit != 0 && i < TEXT_COLOR_CODE_LENGTH) {
                    if ((u16)(digit - '0') < 10) {
                        digit -= '0';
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
                if (i >= TEXT_COLOR_CODE_LENGTH) {
                    self->baseColor.r = (((rgb >> 16) & 0xFF) + 1) >> 1;
                    self->baseColor.g = (((rgb & 0xFF00) >> 8) + 1) >> 1;
                    self->baseColor.b = ((rgb & 0xFF) + 1) >> 1;
                    self->color = self->baseColor;
                    SkipTextChars(self, TEXT_COLOR_CODE_LENGTH);
                } else {
                    self->font = self->defaultFont;
                    self->color = self->defaultColor;
                    done = 1;
                }
            }
            break;
        // The new font is scaled to the default font's line height, in its own color at the text's alpha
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
                    Rgba col = self->inlineFontColor;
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
        case '^':
            if (PeekTextReaderChar(self, 1) == ch) {
                SkipTextChars(self, 1);
                done = 1;
            } else if (PeekTextReaderChar(self, 1) == '.') {
                PopFontScale(self->font);
                SkipTextChars(self, 2);
            } else if (IsWideCharDigit(PeekTextReaderChar(self, 1))
                       && IsWideCharDigit(PeekTextReaderChar(self, 2))) {
                s32 units = PeekTextReaderChar(self, 1);
                s32 tenths = PeekTextReaderChar(self, 2);
                f32 scale = (f32)(units - '0') + (f32)(tenths - '0') * 0.1f;
                // Bug: PushFontScale multiplies by the font's first scale again, which sx and sy already hold.
                PushFontScale(self->font, scale * self->font->sx, scale * self->font->sy);
                SkipTextChars(self, TEXT_SCALE_CODE_LENGTH);
            } else {
                done = 1;
            }
            break;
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
// Reads the next character, acting on the codes before it (text_reader.h), and returns it, 0 at the text's
// end.
s32 ReadTextChar(TextReader* self)
{
    s32 done = 0;
    s32 changed = 1;
    Font* inlineFont = &self->inlineFont;
    do {
        char* code = self->cur;
        switch (*code) {
        // An unfinished color code goes back to the default font and color, and its '~' is drawn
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
                    if (ch - '0' < 10) {
                        digitValue = (s8)ch - '0';
                    } else if (ch - 'A' < 6) {
                        digitValue = (s8)ch - 'A' + 10;
                    } else if (ch - 'a' < 6) {
                        digitValue = (s8)ch - 'a' + 10;
                    } else {
                        break;
                    }
                    digit++;
                    rgb = rgb * 16 + digitValue;
                }
                if (digit - self->cur >= TEXT_COLOR_CODE_LENGTH) {
                    self->baseColor.r = (((rgb >> 16) & 0xFF) + 1) >> 1;
                    self->baseColor.g = (((rgb & 0xFF00) >> 8) + 1) >> 1;
                    self->baseColor.b = ((rgb & 0xFF) + 1) >> 1;
                    self->color = self->baseColor;
                    self->cur += TEXT_COLOR_CODE_LENGTH;
                } else {
                    self->font = self->defaultFont;
                    self->color = self->defaultColor;
                    done = 1;
                }
            }
            break;
        // The new font is scaled to the default font's line height, in its own color at the text's alpha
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
                if (found) {
                    CopyFont(found, inlineFont);
                    self->cur += 2;
                    Font* defaultFont = self->defaultFont;
                    f32 ratio = ((f32)defaultFont->height * defaultFont->sy) / ((f32)inlineFont->height * inlineFont->sy);
                    self->inlineFont.sx *= ratio;
                    self->inlineFont.sy *= ratio;
                    self->font = inlineFont;
                    Rgba color = self->inlineFontColor;
                    color.a = self->color.a;
                    self->color = color;
                    self->fontChanged = changed;
                } else {
                    self->font = self->defaultFont;
                    self->color = self->defaultColor;
                    done = 1;
                    self->fontChanged = changed;
                }
            }
            break;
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
                // Bug: PushFontScale multiplies by the font's first scale again, which sx and sy already hold.
                PushFontScale(font, scale * font->sx, scale * font->sy);
                self->cur += TEXT_SCALE_CODE_LENGTH;
            }
            break;
        default:
            done = 1;
            break;
        }
    } while (!done);
    return *self->cur++;
}
#endif

// Reads the next character of a text of the version's kind.
static inline s32 ReadGameTextChar(GameTextReader* reader)
{
#ifdef VERSION_EU
    return ReadTextCharAnyWidth(reader);
#else
    return ReadTextChar(reader);
#endif
}

// Returns the number of characters of a text, codes left out.
s32 CountTextChars(GameTextReader* self)
{
    s32 count = 0;
    RewindTextReader(self);
    while (ReadGameTextChar(self) != 0) {
        count++;
    }
    return count;
}

// Cuts a text off after count + 1 of its characters, codes left out.
void TruncateReaderText(GameTextReader* self, s32 count)
{
    RewindTextReader(self);
    while (ReadGameTextChar(self) != 0) {
        if (count == 0) {
            break;
        }
        count--;
    }
#ifdef VERSION_EU
    StoreTextReaderChar(self, 0);
#else
    *self->cur = 0;
#endif
}

// Returns the width of a text on one line, newlines counted as characters.
f32 SumTextWidth(GameTextReader* self)
{
    f32 width = 0.0f;
    RewindTextReader(self);
    s32 ch;
    while ((ch = ReadGameTextChar(self)) != 0) {
        width += self->font->Width(ch);
    }
    return width;
}

#ifdef VERSION_EU
// Breaks a text into lines no wider than a limit (0 for none), after the last space or hyphen that fits.
// A word wider than the limit runs past it. The spaces at a line's end are left out of its width.
void BreakTextIntoLines(PalTextReader* self, PalTextLines* lines, f32 limit)
{
    f32 width = 0.0f;
    f32 trailing = width;
    FillMemory(lines, 0, sizeof(PalTextLines));
    PalTextLine* line = lines->lines;
    PalTextLine* end = &lines->lines[PAL_TEXT_LINE_CAPACITY];
    RewindTextReader(self);
    s32 ch;
    while ((ch = ReadTextCharAnyWidth(self)) != 0) {
        s32 pos = GetTextReaderOffset(self);
        f32 charWidth = self->font->Width(ch);
        if (IsWideCharSpace(ch)) {
            if (ch == '\n') {
            newline:
                if (line >= end) {
                    break;
                }
                if (width != 0.0f && trailing != 0.0f) {
                    width -= trailing;
                    trailing = 0.0f;
                }
                line->width = width;
                line++;
                lines->width = MaxF(width, lines->width);
                width = 0.0f;
                if (line < end) {
                    line->start = pos + 1;
                }
                continue;
            }
            trailing += charWidth;
            if (width != 0.0f) {
                width += charWidth;
            }
        } else {
            width += charWidth;
            trailing = 0.0f;
        }
        if (limit == 0.0f || !(limit < width)) {
            continue;
        }
        if ((u32)lines->count >= PAL_TEXT_LINE_CAPACITY) {
            break;
        }
        charWidth = width - charWidth;
        f32 fitting = charWidth;
        s32 back = -1;
        while (pos + back >= line->start) {
            s32 previous = PeekTextReaderChar(self, back - 1);
            if (previous == '\n') {
                break;
            }
            if (IsWideCharSpace(previous) || previous == '-') {
                width = charWidth;
                trailing = IsWideCharSpace(previous) ? (f32)self->font->spaceWidth * self->font->sx : 0.0f;
                AdvanceTextReader(self, back);
                pos = GetTextReaderOffset(self);
                goto newline;
            }
            back--;
            charWidth -= self->font->Width(previous);
        }
        if (!(charWidth > 0.0f)) {
            continue;
        }
        // Width is left over when the font has changed within the line: break before this character
        AdvanceTextReader(self, -1);
        width = fitting;
        pos = GetTextReaderOffset(self);
        goto newline;
    }
    if (line < end) {
        if (width != 0.0f && trailing != 0.0f) {
            width -= trailing;
        }
        line->width = width;
        line++;
        lines->width = MaxF(width, lines->width);
    }
    lines->limit = limit;
    lines->count = line - lines->lines;
    lines->height = (f32)lines->count * ((f32)self->defaultFont->height * self->defaultFont->sy);
}

// Draws a text in a layout's rectangle, in the layout's lines or, when it has none, on one line, aligned
// as the layout says. The spaces a line begins with are skipped.
void DrawWrappedAlignedText(PalTextReader* self, TextBoxLayout* layout, Vec4U* clip, GifWriter* writer)
{
    PalTextLine single;
    PalTextLine* line;
    PalTextLine* end;
    s32 lineCount;
    f32 penX;
    f32 penY;
    s32 atLineStart = 1;
    s32 skippingSpaces = 1;
    s32 ch;
    PalTextLines* lines = layout->lines;
    if (lines) {
        line = lines->lines;
        end = line + lines->count;
        lineCount = lines->count;
    } else {
        single.start = 0;
        single.width = SumTextWidth(self);
        line = &single;
        end = line + 1;
        lineCount = 1;
    }
    if (layout->verticalAlign == TEXT_ALIGN_START) {
        penY = layout->y;
    } else {
        f32 textHeight = (f32)lineCount * ((f32)self->defaultFont->height * self->defaultFont->sy);
        if (layout->verticalAlign == TEXT_ALIGN_END) {
            penY = (layout->y + layout->h) - textHeight;
        } else {
            penY = layout->y + (layout->h - textHeight) * 0.5f;
        }
    }
    Rgba color = layout->color;
    SetTextDefaultColor(self, &color);
    Font* started = NULL;
    s32 alignEnd = TEXT_ALIGN_END;
    RewindTextReader(self);
    while ((ch = ReadTextCharAnyWidth(self)) != 0) {
        s32 pos = GetTextReaderOffset(self);
        if (!atLineStart && line < end && pos >= line->start) {
            atLineStart = 1;
            skippingSpaces = 1;
            penY += (f32)self->defaultFont->height * self->defaultFont->sy;
        }
        if (atLineStart) {
            if (layout->horizontalAlign == TEXT_ALIGN_START) {
                penX = layout->x;
            } else if (layout->horizontalAlign == alignEnd) {
                penX = (layout->x + layout->w) - line->width;
            } else {
                penX = layout->x + (layout->w - line->width) * 0.5f;
            }
            line++;
            atLineStart = 0;
        }
        if (!started) {
            self->font->Begin(clip, writer);
            started = self->font;
        } else if (self->fontChanged) {
            self->font->Flush(writer);
            self->fontChanged = 0;
        }
        if (skippingSpaces && IsWideCharSpace(ch)) {
            continue;
        }
        skippingSpaces = 0;
        u32 drawColor = self->color.word;
        penX += self->font->Draw(penX, penY, ch, drawColor, writer);
    }
    self->font->End(clip, writer);
}
#else
// Wraps a text in place as WrapFontString does a string, and returns its number of lines.
// Bug: in a word wider than the limit the newline goes over the character after the one that passes it,
// even over the text's end, and its line is counted twice.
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
        if (limit != 0.0f && limit < width) {
            char* scan = self->cur - 1;
            while (scan >= self->text) {
                if (*scan == '\n') {
                    break;
                }
                if (*scan == ' ' || *scan == '\t') {
                    width = 0.0f;
                    self->cur = scan + 1;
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

// Wraps a text to a limit and returns its height.
f32 MeasureTextHeight(TextReader* self, f32 limit)
{
    f32 lineHeight = (f32)self->defaultFont->height * self->defaultFont->sy;
    return lineHeight * (f32)WrapTextLines(self, limit);
}

// Returns the width of a text's widest line.
f32 MeasureTextWidth(TextReader* self)
{
    f32 best = 0.0f;
    RewindTextReader(self);
    f32 width = 0.0f;
    s32 ch;
    while ((ch = ReadTextChar(self)) != 0) {
        if (ch == '\n') {
            best = Greater(best, width);
            width = 0.0f;
        } else {
            width += self->font->Width(ch);
        }
    }
    best = Greater(best, width);
    return best;
}

// Wraps a text to a limit and measures it; either out pointer may be null.
void MeasureText(TextReader* self, f32 limit, f32* outWidth, f32* outHeight)
{
    s32 lines = WrapTextLines(self, limit);
    f32 width = MeasureTextWidth(self);
    f32 lineHeight = (f32)self->defaultFont->height * self->defaultFont->sy;
    f32 height = (f32)lines * lineHeight;
    if (outWidth) {
        *outWidth = width;
    }
    if (outHeight) {
        *outHeight = height;
    }
}

// Draws a text in a layout's rectangle, a line for each newline in it, aligned as the layout says.
void DrawAlignedText(TextReader* self, TextBoxLayout* layout, Vec4U* clip, GifWriter* writer)
{
    f32 lineWidths[64];
    Rgba color;
    s32 atLineStart = 1;
    s32 lastLine = 0;
    f32 penY;
    f32 penX;
    s32 ch;
    // Aligning a line takes its width before it is drawn
    FillMemory(lineWidths, 0, sizeof(lineWidths));
    RewindTextReader(self);
    while ((ch = ReadTextChar(self)) != 0) {
        if (ch == '\n') {
            lastLine++;
        } else {
            lineWidths[lastLine] += self->font->Width(ch);
        }
    }
    if (layout->verticalAlign == TEXT_ALIGN_START) {
        penY = layout->y;
    } else {
        f32 textHeight = (f32)(lastLine + 1) * ((f32)self->defaultFont->height * self->defaultFont->sy);
        if (layout->verticalAlign == TEXT_ALIGN_END) {
            penY = (layout->y + layout->h) - textHeight;
        } else {
            penY = layout->y + (layout->h - textHeight) * 0.5f;
        }
    }
    color = layout->color;
    SetTextDefaultColor(self, &color);
    Font* started = NULL;
    RewindTextReader(self);
    s32 lineIndex = 0;
    s32 drawnCh;
    while ((drawnCh = ReadTextChar(self)) != 0) {
        if (drawnCh == '\n') {
            atLineStart = 1;
            lineIndex++;
            penY += (f32)self->defaultFont->height * self->defaultFont->sy;
            continue;
        }
        if (atLineStart) {
            if (layout->horizontalAlign == TEXT_ALIGN_START) {
                penX = layout->x;
            } else {
                f32 lineWidth = lineWidths[lineIndex];
                if (layout->horizontalAlign == TEXT_ALIGN_END) {
                    penX = (layout->x + layout->w) - lineWidth;
                } else {
                    penX = layout->x + (layout->w - lineWidth) * 0.5f;
                }
            }
            atLineStart = 0;
        }
        if (!started) {
            self->font->Begin(clip, writer);
            started = self->font;
        } else if (self->fontChanged) {
            self->font->Flush(writer);
            self->fontChanged = 0;
        }
        penX += self->font->Draw(penX, penY, drawnCh, self->color.word, writer);
    }
    self->font->End(clip, writer);
}
#endif

// The part of video memory the fonts' images have, in blocks of 256 bytes.
#define FONT_VRAM_START 0x1400
#define FONT_VRAM_LIMIT 0x1E00

// Places the images of every loaded font in video memory, one after another.
void UploadAllFontImages(void)
{
    BumpAllocator allocator;
    InitBumpAllocator(&allocator, FONT_VRAM_START, FONT_VRAM_LIMIT);
    for (s32 i = 0; i < g_fontCount; i++) {
        UploadFontImages(&g_fontRecords[i], &allocator);
    }
}

// The key that names each font after a '&' in a text, by FontId; PAL also takes its full-width form.
s8 g_fontEscapeKeys[] = "02134";
#ifdef VERSION_EU
u16 g_fontEscapeWideKeys[] = { 0xFF10, 0xFF12, 0xFF11, 0xFF13, 0xFF14, 0 };
#endif
// The offset of a turned glyph's texture coordinates: half a texel back.
s32 g_glyphUOffset = -8;
s32 g_glyphVOffset = -8;
s32 g_fontCount = 0;
Font* g_fontRecords = NULL;                 // the loaded fonts, g_fontCount of them
Font* g_fonts[FONT_SLOT_COUNT] = {NULL};    // the same by FontId
Font* g_defaultFont = NULL;
