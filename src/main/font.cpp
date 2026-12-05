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

void CopyFont(Font*, Font*);
void RewindTextReader(TextReader* self);
FontGlyph* FindFontGlyph(Font* self, u8 key);
void SetFontClipRect(Font* unused, Vec4U* rect, PacketWriter* writer);
s32 AddFontImagesToFrame(Font* self, void* writer);
s32 WrapFontString(Font* self, u8* s, f32 w);
void func_0015E678(void);
void SetTextDefaultColor(TextReader* self, LayoutRgba* p);
Font* FindFontByKeyChar(s32 id);
void PopFontScale(Font* font);
void PushFontScale(Font* font, f32 su, f32 sv);
void DrawFontQuad(Font* self, u32 color, f32 x0, f32 y0, f32 x1, f32 y1,
                   f32 u0, f32 v0, f32 u1, f32 v1, PacketWriter* writer);
// The font table names this one; PAL's own definition takes the key as a u16.
void DrawFontGlyphTurned(Font* self, s8 key, u32 color, PacketWriter* writer, f32 x, f32 y);
extern "C" void HandleAbstractCall();

// Forgets the default font.
void ClearDefaultFont(void)
{
    g_defaultFont = 0;
}

// True when the id is not -1 and a font is registered under it.
s32 IsFontLoaded(s32 id)
{
    if (id == -1) {
        goto none;
    }
    if (g_fonts[id] != 0) {
        goto some;
    }
none:
    return 0;
some:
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

// Looks a character up in the table of five font escape keys and returns the font at the same
// index, or 0; the text reader uses it for font changes inside a text.
Font* FindFontByKeyChar(s32 keyChar)
{
    s8 key = (s8)keyChar;
    s32 i = 0;
    while (i < 5 && key != g_fontEscapeKeys[i]) {
        i++;
    }
    if (i < 5) {
        return g_fonts[i];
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
    CopyMemory(dst->stack, src->stack, src->depth << 3);
    dst->useTestWord = src->useTestWord;
    dst->testWord = src->testWord;
    dst->drawZ = src->drawZ;
}

// Slot 4 of the font: sets the GS clip (scissor) register to the rectangle rect (x, y, width, height),
// y scaled by 0.4545 for the interlaced frame; does nothing for a null rectangle.
void SetFontClipRect(Font* unused, Vec4U* rect, PacketWriter* writer)
{
    if (rect != 0) {
        s32 right = (s32)(rect->x + rect->z) - 1;
        s32 bottom = (s32)((rect->y + rect->w) * 0.454545468f) - 1;
        s32 top = (s32)(rect->y * 0.454545468f);
        s32 left = (s32)rect->x;
        BeginGifTag(writer, 0, 1, 0xE);
        u64 key = (u64)left | ((u64)right << 16) | ((u64)top << 32) | ((u64)bottom << 48);
        AddGifRegisterWrite(writer, 0x40, key);
    }
}

// Slot 7 of the font: restores the clip register to the full-screen rectangle when a rectangle was
// set.
void ResetFontClipRect(Font* unused, Vec4U* clip, PacketWriter* writer)
{
    if (clip != 0) {
        BeginGifTag(writer, 0, 1, 0xE);
        AddGifRegisterWrite(writer, 0x40, 0xDF0000027F0000UL);
    }
}

// The width of a string in this font (the sum of its characters' advances); 0 for a null string.
f32 MeasureFontString(Font* self, const char* s)
{
    f32 acc;
    const char* cur;
    if (s == 0) {
        return 0.0f;
    }
    cur = s;
    acc = 0.0f;
    while (*cur != 0) {
        const FontVt* vt = self->vt;
        acc = acc + vt->width((Font*)((u8*)self + vt->adj3), (s8)(u8)*cur++);
    }
    return acc;
}

// The height of a string wrapped to a width in this font: line height times scale times the number
// of lines.
f32 MeasureFontStringHeight(Font* self, u8* s, f32 width)
{
    f32 lineHeight = (f32)self->height * self->sy;
    s32 lines = WrapFontString(self, s, width);
    return lineHeight * (f32)lines;
}

// Counts the lines the string takes when its width is limited to width (0 meaning no limit): the
// width is summed from the font's glyph widths, and where it passes the limit the string breaks at the last space
// or tab, by replacing it with a newline. Returns the number of lines.
s32 WrapFontString(Font* self, u8* s, f32 width)
{
    s32 count = 1;
    s8* cur = (s8*)s;
    f32 acc = 0.0f;
    while (*cur != 0) {
        s32 c = (s8)(s32)*(u8*)cur;
        if (c == 10) {
            acc = 0.0f;
            count++;
        } else {
            const FontVt* vt = self->vt;
            acc += vt->width((Font*)((u8*)self + vt->adj3), c);
        }
        // Past the limit: break at the last space or tab of the line, or here when it has none
        if (width != 0.0f && width < acc) {
            s8* back = cur;
            while (back >= (s8*)s) {
                s8 prev = *back;
                if (prev == 10) {
                    break;
                }
                if (prev == 32 || prev == 9) {
                    cur = back;
                    acc = 0.0f;
                    *cur = 10;
                    count++;
                    break;
                }
                back--;
            }
            if (acc != 0.0f) {
                *cur = 10;
                count++;
                acc = 0.0f;
            }
        }
        cur++;
    }
    return count;
}

LINKER_REMNANT(func_0015C630);

// Draws a string with a font in a layout rectangle: begins the draw (with the clip), finds the
// first line's y from the vertical alignment, and for each line finds x from the horizontal
// alignment (0 left, 1 centre, 2 right) and draws the characters, advancing by each glyph's width.
// A newline moves down one line height.
void DrawFontString(Font *self, const char *str, TextBoxLayout *layout, Vec4U *clip, PacketWriter *writer)
{
  const char *p;
  const char *next;
  s32 pending = 1;
  f32 x;
  f32 y;
  self->vt->begin((Font*) (((u8*) self) + self->vt->adj4), clip, writer);
  // The first line's y: the top, or the text's height (one line per newline) up from the bottom
  // or centred
  if (layout->verticalAlign == TEXT_ALIGN_START)
  {
    y = layout->y;
  }
  else
  {
    f32 scale = self->sy;
    f32 textHeight = ((f32) self->height) * scale;
    const char *scan = str;
    if ((*scan) != 0)
    {
      do
      {
        if ((*(scan++)) == '\n')
        {
          textHeight += ((f32) self->height) * scale;
        }
      }
      while ((*scan) != 0);
    }
    if (layout->verticalAlign == TEXT_ALIGN_END)
    {
      y = (layout->y + layout->h) - textHeight;
    }
    else
    {
      y = layout->y + ((layout->h - textHeight) * 0.5f);
    }
  }
  // Draw each line, starting it at x from the horizontal alignment of its own width
  for (p = str; (*p) != 0; p = next)
  {
    f32 half = 0.5f;
    s32 right = TEXT_ALIGN_END;
    char ch = *((const u8 *) p);
    next = p + 1;
    if (ch == '\n')
    {
      pending = 1;
      y += ((f32) self->height) * self->sy;
    }
    else
    {
      if (pending != 0)
      {
        if (layout->horizontalAlign == TEXT_ALIGN_START)
        {
          x = layout->x;
        }
        else
        {
          const char *scan;
          x = 0.0f;
          for (scan = p; (*scan != 0) && (*scan != '\n'); scan++)
          {
            x += self->vt->width((Font *) (((u8 *) self) + self->vt->adj3), *scan);
          }
          if (layout->horizontalAlign == right)
          {
            x = (layout->x + layout->w) - x;
          }
          else
          {
            x = layout->x + ((layout->w - x) * half);
          }
        }
        pending = 0;
      }
      x += self->vt->draw(x, y, (Font*) (((u8*) self) + self->vt->adj6), *p, layout->color.value, writer);
    }
  }

  self->vt->end((Font*) (((u8*) self) + self->vt->adj7), clip, writer);
}

// Pushes the font's current scale and makes the new one the first pushed scale times su and sv.
void PushFontScale(Font* font, f32 su, f32 sv)
{
    FontScale* saved = &font->stack[font->depth++];
    saved->x = font->sx;
    saved->y = font->sx;
    font->sx = font->stack[0].x * su;
    font->sy = font->stack[0].y * sv;
}

// Takes the last scale off the font's scale stack and makes it current.
void PopFontScale(Font* font) { font->depth--; FontScale* saved = &font->stack[font->depth]; font->sx = saved->x; font->sy = saved->y; }

// Slot 1 of the font: allocates a copy of the font with its scales multiplied by x and y.
Font* CloneFont(Font* font, f32 x, f32 y)
{
    Font* out = (Font*)AllocateObjectMemory(0x88);
    out->vt = (const FontVt*)&g_fontMethods;
    CopyFont(font, out);
    out->sx *= x;
    out->sy *= y;
    return out;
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
    // retail's caller passes the key sign-extended, as a signed char
    return ((FontGlyph* (*)(Font*, s8))FindFontGlyph)(self, (s8)key) != 0;
}

// Slot 3 of the font: the advance of one character: its glyph's width plus 1 times the scale, or
// the default advance when it has no glyph.
f32 GetFontCharWidth(Font* self, s8 key)
{
    // retail's caller passes the key sign-extended, as a signed char
    FontGlyph* glyph = ((FontGlyph* (*)(Font*, s8))FindFontGlyph)(self, key);
    f32 x;
    f32 y;
    if (glyph == 0) {
        x = self->sx;
        y = (f32)self->advance;
    } else {
        x = (f32)(glyph->w + 1);
        y = self->sx;
    }
    return x * y;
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

// Starts a text draw: sets the clip rectangle, adds the font's images if needed, and writes the GS
// state (alpha test, texture and the sprite register list) the glyph sprites that follow use.
void BeginFontDraw(Font* self, Vec4U* clip, void* writer)
{
    SetFontClipRect(self, clip, (PacketWriter*)writer);
    s32 ok = AddFontImagesToFrame(self, writer);
    BeginGifTag((PacketWriter*)writer, 6, 1, 0xE);
    if (ok != 0) {
        AddGifRegisterWrite((PacketWriter*)writer, 0x3F, 0);
    }
    s64 test = 0x31001;
    if (self->useTestWord != 0) {
        test = self->testWord;
    }
    AddGifRegisterWrite((PacketWriter*)writer, 0x47, test);
    AddGifRegisterWrite((PacketWriter*)writer, 0x42, 0x44);
    AddGifRegisterWrite((PacketWriter*)writer, 6, self->texWord);
    AddGifRegisterWrite((PacketWriter*)writer, 0x14, 0x60);
    AddGifRegisterWrite((PacketWriter*)writer, 8, 5);
    AddGifRegisterWrite((PacketWriter*)writer, 0, 0x1D6);
    BeginGifRegListTag((PacketWriter*)writer, 5, 0x43431);
}

// A slot of the font's method table: adds the font's images to the frame and opens a GIF tag
// setting up the texture state for drawing glyphs.
void BeginFontGlyphPacket(Font* self, void* writer)
{
    s32 ok = AddFontImagesToFrame(self, writer);
    BeginGifTag((PacketWriter*)writer, 6, 1, 0xE);
    if (ok != 0) {
        AddGifRegisterWrite((PacketWriter*)writer, 0x3F, 0);
    }
    AddGifRegisterWrite((PacketWriter*)writer, 6, self->texWord);
    AddGifRegisterWrite((PacketWriter*)writer, 0, 0x1D6);
    BeginGifRegListTag((PacketWriter*)writer, 5, 0x43431);
}

// Writes the vertices of one glyph (two UV and two position entries of a sprite) at x, y with the
// font's scale and colour (the alpha scaled to the GS range), when it is on the screen. Returns the
// advance in pixels (glyph width plus 1, or the font's default advance for a missing glyph, times
// the scale).
f32 DrawFontGlyph(f32 x, f32 y, Font* self, s8 key, u32 color, PacketWriter* writer)
{
    // retail's caller passes the key sign-extended, as a signed char
    FontGlyph* glyph = ((FontGlyph* (*)(Font*, s8))FindFontGlyph)(self, key);
    if (glyph != 0) {
        s32 shift = (s32)((self->texWordU >> 30) & 0xF);
        s32 texHeight = 1 << shift;
        f32 drawHeight = (f32)self->height * self->sy;
        f32 drawWidth = (f32)glyph->w * self->sx;
        f32 right = x + drawWidth;
        f32 bottom = y + drawHeight;
        if (0.0f <= right && x <= 640.0f && 0.0f <= bottom && y <= 492.80002f) {
            u32 tag = (color & 0xFFFFFF) | ((((color >> 24) + 1) & 0x1FE) << 23);
            AddGifRegListFloat(writer, tag, 0.0f);
            AddGifUvRegListEntry(writer, glyph->u << 4, (texHeight - glyph->v) << 4);
            AddGifXyzfRegListEntry(writer, (s32)((x + 1728.0f) * 16.0f),
                          (s32)((y * 0.45454547f + 1936.0f) * 16.0f), self->drawZ, 0);
            AddGifUvRegListEntry(writer, (glyph->u + glyph->w) << 4, (texHeight - (glyph->v + self->height)) << 4);
            AddGifXyzfRegListEntry(writer, (s32)((right + 1728.0f) * 16.0f),
                          (s32)((bottom * 0.45454547f + 1936.0f) * 16.0f), self->drawZ, 0);
        }
        return (f32)(glyph->w + 1) * self->sx;
    }
    return (f32)self->advance * self->sx;
}

// Draws one glyph of the font turned a quarter turn (the glyph's width runs along y and its height
// along x) at x, y with the given colour, when it is on the screen (640 by 492.8): adds the font's
// images to the frame if needed and writes the sprite's GIF tag, UVs and positions.
void DrawFontGlyphTurned(Font* self, s8 key, u32 color, PacketWriter* writer, f32 x, f32 y)
{
    // retail's caller passes the key sign-extended, as a signed char
    FontGlyph* glyph = ((FontGlyph* (*)(Font*, s8))FindFontGlyph)(self, key);
    if (glyph != 0) {
        s32 shift = (s32)((self->texWordU >> 30) & 0xF);
        s32 texHeight = 1 << shift;
        f32 drawHeight = (f32)self->height * self->sy;
        f32 drawWidth = (f32)glyph->w * self->sx;
        f32 right = x + drawHeight;
        f32 bottom = y + drawWidth;
        if (0.0f <= right && x <= 640.0f && 0.0f <= bottom && y <= 492.80002f) {
            // The texture's corners, moved by half a texel (g_glyphUOffset, g_glyphVOffset)
            s32 u0 = (glyph->u << 4) + g_glyphUOffset;
            s32 v0 = ((texHeight - glyph->v) << 4) + g_glyphVOffset;
            s32 u1 = ((glyph->u + glyph->w) << 4) + g_glyphUOffset;
            s32 v1 = ((texHeight - (glyph->v + self->height)) << 4) + g_glyphVOffset;
            // A packet of its own: the font's images when not yet in this frame, then the test,
            // blending, texture and clamp registers and a textured triangle strip
            s32 ok = AddFontImagesToFrame(self, writer);
            BeginGifTag(writer, 6, 1, 0xE);
            if (ok != 0) {
                AddGifRegisterWrite(writer, 0x3F, (u64)0);
            }
            u64 test = 0x31001;
            if (self->useTestWord != 0) {
                test = self->testWord;
            }
            AddGifRegisterWrite(writer, 0x47, (u64)test);
            AddGifRegisterWrite(writer, 0x42, (u64)0x44);
            AddGifRegisterWrite(writer, 6, (u64)self->texWordU);
            AddGifRegisterWrite(writer, 0x14, (u64)0x60);
            AddGifRegisterWrite(writer, 8, (u64)5);
            AddGifRegisterWrite(writer, 0, (u64)0x1D4);
            // The four corners: the glyph's width runs up the screen from its bottom, its height
            // across
            BeginGifRegListTag(writer, 9, 0x434343431ULL);
            u32 tag = (color & 0xFFFFFF) | ((((color >> 24) + 1) & 0x1FE) << 23);
            AddGifRegListFloat(writer, tag, 0.0f);
            AddGifUvRegListEntry(writer, u0, v0);
            s32 sx = (s32)((x + 1728.0f) * 16.0f);
            s32 sy = (s32)((bottom * 0.45454547f + 1936.0f) * 16.0f);
            AddGifXyzfRegListEntry(writer, sx, sy, self->drawZ, 0);
            AddGifUvRegListEntry(writer, u1, v0);
            s32 sy2 = (s32)((y * 0.45454547f + 1936.0f) * 16.0f);
            AddGifXyzfRegListEntry(writer, sx, sy2, self->drawZ, 0);
            AddGifUvRegListEntry(writer, u0, v1);
            s32 sx2 = (s32)((right + 1728.0f) * 16.0f);
            AddGifXyzfRegListEntry(writer, sx2, sy, self->drawZ, 0);
            AddGifUvRegListEntry(writer, u1, v1);
            AddGifXyzfRegListEntry(writer, sx2, sy2, self->drawZ, 0);
            self->vt->end((Font*)((u8*)self + self->vt->adj7), 0, &g_gsPacketWriter);
        }
    }
}

// Writes the vertices of one coloured rectangle from x0, y0 to x1, y1 with the texture area u0, v0
// to u1, v1 (the alpha scaled to the GS range).
void DrawFontQuad(Font* self, u32 color, f32 x0, f32 y0, f32 x1, f32 y1,
                   f32 u0, f32 v0, f32 u1, f32 v1, PacketWriter* writer)
{
    color = (color & 0xFFFFFF) | ((((color >> 24) + 1) & 0x1FE) << 23);
    AddGifRegListFloat(writer, color, 0.0f);
    AddGifUvRegListEntry(writer, (s32)(u0 * 16.0f), (s32)(v0 * 16.0f));
    AddGifXyzfRegListEntry(writer, (s32)((x0 + 1728.0f) * 16.0f), (s32)((y0 * 0.45454547f + 1936.0f) * 16.0f), self->drawZ, 0);
    AddGifUvRegListEntry(writer, (s32)(u1 * 16.0f), (s32)(v1 * 16.0f));
    AddGifXyzfRegListEntry(writer, (s32)((x1 + 1728.0f) * 16.0f), (s32)((y1 * 0.45454547f + 1936.0f) * 16.0f), self->drawZ, 0);
}

// Draws a text frame (a border cut from one font glyph, FrameStyle) around the layout's rectangle
// with the style's padding and scale: the glyph's texture rectangle is cut into corners and edges
// and drawn as the sprites of the frame around the rectangle.
void DrawFontFrame(Font* self, FrameStyle* style, TextBoxLayout* layout, PacketWriter* writer)
{
    // retail's caller passes the key sign-extended, as a signed char
    FontGlyph* glyph = ((FontGlyph* (*)(Font*, s8))FindFontGlyph)(self, style->glyph);
    if (glyph != 0) {
        PushFontScale(style->font, style->scaleX, style->scaleY);
        // The frame's grid: x0 to x3 and y0 to y3 are the outer and inner edges of its corners,
        // the padding outside the layout's rectangle; the glyph's texture is cut at its middle
        f32 top = layout->y;
        f32 sx = self->sx;
        f32 left = layout->x;
        s32 uRight = glyph->u + glyph->w;
        f32 x2 = left + layout->w + style->paddingX * sx;
        f32 cornerWidth = (f32)glyph->w * sx;
        f32 x1 = left - style->paddingX * sx;
        s32 texHeight = 1 << (s32)((self->texWordU >> 30) & 0xF);
        s32 height = self->height;
        f32 sy = self->sy;
        s32 vTop = texHeight - glyph->v;
        f32 x0 = x1 - cornerWidth;
        s32 vBottom = texHeight - (glyph->v + height);
        f32 u1 = (f32)((glyph->u + uRight) / 2);
        f32 v1 = (f32)((vTop + vBottom) / 2);
        f32 u0 = (f32)glyph->u;
        f32 y1 = top - style->paddingY * sy;
        f32 v0 = (f32)vTop;
        f32 x3 = x2 + cornerWidth;
        f32 y2 = top + layout->h + style->paddingY * sy;
        f32 y0 = y1 - (f32)height * sy;
        f32 y3 = y2 + (f32)height * sy;
        self->vt->begin((Font*)((u8*)self + self->vt->adj4), 0, writer);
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
        self->vt->end((Font*)((u8*)self + self->vt->adj7), 0, writer);
    }
}

extern const VtableEntry g_fontMethods[22] = {{0, 0}, {0, (void (*)())CloneFont}, {0, (void (*)())HasFontGlyph}, {0, (void (*)())GetFontCharWidth}, {0, (void (*)())BeginFontDraw}, {0, (void (*)())BeginFontGlyphPacket}, {0, (void (*)())DrawFontGlyph}, {0, (void (*)())ResetFontClipRect}, {0, (void (*)())(void (*)(Font*, s8, u32, PacketWriter*, f32, f32))DrawFontGlyphTurned}, {0, (void (*)())DrawFontFrame}, {0, 0}, {0, 0}, {0, HandleAbstractCall}, {0, HandleAbstractCall}, {0, HandleAbstractCall}, {0, (void (*)())SetFontClipRect}, {0, HandleAbstractCall}, {0, HandleAbstractCall}, {0, (void (*)())ResetFontClipRect}, {0, HandleAbstractCall}, {0, HandleAbstractCall}, {0, 0}};

// Loads a font from the stream: a 0x10-byte header (the images, the sizes, the scale and the glyph
// count), registers it under its id, and allocates and reads the glyph table.
void LoadFont(Font* obj, BufferedStream* src)
{
    FontHeader header;
    ReadBufferedStreamBytes(src, 0x10, &header);
    s32 idx = header.id;
    obj->id = idx;
    g_fonts[idx] = obj;
    obj->imgA = (ImageRecord*)((u8*)g_imageRecordsA + header.imageIndex * 32);
    void* palette;
    if (header.paletteIndex != 0xFFFF) {
        palette = (u8*)g_imageRecordsB + header.paletteIndex * 24;
    } else {
        palette = 0;
    }
    obj->imgB = (PaletteRecord*)palette;
    s32 glyphCount = header.glyphCount;
    s32 first = header.b4, advance = header.advance, height = header.height; f32 scale = header.scale;
    obj->f00 = first;
    obj->sx = scale;
    obj->glyphCount = glyphCount;
    obj->height = height;
    obj->advance = advance;
    obj->sy = scale;
    obj->glyphs = (FontGlyph*)AllocateFrontMemory(glyphCount << 3);
    ReadBufferedStreamBytes((BufferedStream*)src, obj->glyphCount << 3, obj->glyphs);
}

// Builds the packets that upload a font's glyph image (and its palette, if it has one) to the GS:
// allocates each one's space, sets the font's texture word and keeps the packet data in the font.
void UploadFontImages(Font* self, void* vramCursor)
{
    FontUploadFrame f;
    s32 address;

    (void)InitGifPacket(&f.a);
    ImageRecord* image = self->imgA;
    address = AllocateBump((s32*)vramCursor, image->bumpSize);
    BuildImageTexRegister(self->imgA, address);
    self->texWordU = self->imgA->texWord;
    UsePacketBufferMemory(&f.a, 16, f.buf);
    StartImageUpload(self->imgA, address, &f.a);
    DetachPacketBufferCopy(&f.a, &self->imageTagCount, 0, &self->imageTagData, 7);
    if (self->imgB != 0) {
        address = AllocateBump((s32*)vramCursor, self->imgB->bumpSize);
        BuildPaletteTexRegister(self->imgB, address);
        u64 texWord = self->texWordU;
        texWord |= self->imgB->texWordBits;
        self->texWordU = texWord;
        UsePacketBufferMemory(&f.a, 16, f.buf);
        StartPaletteUpload(self->imgB, address, &f.a);
        DetachPacketBufferCopy(&f.a, &self->paletteTagCount, 0, &self->paletteTagData, 7);
    }
}

// Finds a key's glyph by binary search of the font's glyph table (8-byte entries sorted by key),
// or 0. The element's address is written off + (u32)glyphs, the form retail's code has.
FontGlyph* FindFontGlyph(Font* self, u8 key)
{
    s32 lo = 0;
    s32 hi = self->glyphCount - 1;

    if (hi >= 0) {
        do {
            s32 mid = (hi + lo) / 2;
            s32 off = mid * 8;
            FontGlyph* glyph = (FontGlyph*)(off + (u32)self->glyphs);
            s32 diff = key - glyph->key;

            if (diff == 0) {
                return glyph;
            }
            if (diff > 0) {
                lo = mid + 1;
            } else {
                hi = mid - 1;
            }
        } while (!(hi < lo));
    }
    return 0;
}

// Sets up a text reader on a string and a default font, with every colour at 0xFF808080 (opaque,
// half intensity), and rewinds it.
TextReader* InitTextReader(TextReader* self, char* text, Font* font)
{
    self->inlineFont.vt = (const FontVt*)&g_fontMethods;
    self->start = text;
    self->defaultFont = font;
    self->inlineFontColorBits = 0xFF808080;
    self->defaultColorBits = 0xFF808080;
    self->baseColorBits = 0xFF808080;
    self->colorBits = 0xFF808080;
    RewindTextReader(self);
    return self;
}

// Puts the reader back at the start of the text with the default font and default colour.
void RewindTextReader(TextReader* self)
{
    s32 word;
    self->cur = (char*)self->text;
    self->font = self->defaultFont;
    // a field access here changes retail's code (the packed word copies)
    word = ((U32P*)((u8*)self + 0xA4))->v;
    ((U32P*)((u8*)self + 0xA0))->v = word;
    word = ((U32P*)((u8*)self + 0xA0))->v;
    ((U32P*)((u8*)self + 0x9C))->v = word;
    self->fontChanged = 0;
}

// Sets the reader's default colour, which colour codes in the text go back to, and the current
// colour.
void SetTextDefaultColor(TextReader* self, LayoutRgba* color)
{
    // a field access here changes retail's code (the packed word stores)
    u8* dst = (u8*)self;
    s32 word = ((U32P*)color)->v;
    ((U32P*)(dst + 0xA4))->v = word;
    word = ((U32P*)(dst + 0xA4))->v;
    ((U32P*)(dst + 0x9C))->v = word;
}

// Returns the next character of the text reader's string (0 at the end), handling inline codes on
// the way: "~RRGGBB" sets the colour and "~." restores the default, "&id" and "&." change the font,
// "^dd" and "^." the scale, and "~~" gives a literal "~".
s32 ReadTextChar(TextReader* self)
{
    s32 done = 0;
    s32 changed = 1;
    Font* inlineFont = &self->inlineFont;
    do {
        char* cur = self->cur;
        switch (*cur) {
        // A colour code: six hex digits, halved to the GS's range; "~." takes the default colour
        // back, "~~" gives a '~', and an unfinished code resets the font and colour and gives
        // the '~'
        case '~':
            if (cur[1] == '~') {
                self->cur = (char*)cur + 1;
                done = 1;
            } else if (cur[1] == '.') {
                self->baseColor = self->defaultColor;
                self->color = self->baseColor;
                self->cur += 2;
            } else {
                char* digit = cur + 1;
                u32 acc = 0;
                while (*digit != 0 && digit - self->cur < 7) {
                    u32 ch = (u8)*digit;
                    u32 d;
                    if (ch - '0' < 10)
                        d = (s8)ch - '0';
                    else if (ch - 'A' < 6)
                        d = (s8)ch - 55;
                    else if (ch - 'a' < 6)
                        d = (s8)ch - 87;
                    else
                        break;
                    digit++;
                    acc = (acc << 4) + d;
                }
                if (digit - self->cur >= 7) {
                    self->baseColor.r = ((acc >> 16) & 0xFF) + 1 >> 1;
                    self->baseColor.g = ((acc & 0xFF00) >> 8) + 1 >> 1;
                    self->baseColor.b = (acc & 0xFF) + 1 >> 1;
                    self->color = self->baseColor;
                    self->cur += 7;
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
            if (cur[1] == '&') {
                self->cur = (char*)cur + 1;
                done = 1;
            } else if (cur[1] == '.') {
                self->font = self->defaultFont;
                self->color = self->baseColor;
                self->fontChanged = changed;
                self->cur += 2;
            } else {
                Font* found = FindFontByKeyChar(cur[1]);
                if (found != 0) {
                    CopyFont(found, inlineFont);
                    self->cur += 2;
                    Font* d = self->defaultFont;
                    f32 ratio = ((f32)d->height * d->sy) / ((f32)inlineFont->height * inlineFont->sy);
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
            if (cur[1] == '^') {
                self->cur = (char*)cur + 1;
                done = 1;
            } else if (cur[1] == '.') {
                PopFontScale(self->font);
                self->cur += 2;
            } else {
                f32 scale = (f32)(cur[1] - '0') + (f32)(cur[2] - '0') * 0.1f;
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

// Rewinds the reader and skips n characters (fewer at the end of the text).
void SeekTextReader(TextReader* self, s32 n)
{
    RewindTextReader(self);
    for (;;) {
        if (ReadTextChar(self) == 0) {
            break;
        }
        if (n == 0) {
            break;
        }
        n--;
    }
    *self->cur = 0;
}

// The total width of the text on one line: the sum of every character's advance, newlines included.
f32 SumTextWidth(TextReader* self)
{
    f32 acc = 0.0f;
    RewindTextReader(self);
    s32 ch;
    while ((ch = ReadTextChar(self)) != 0) {
        Font* font = self->font;
        const FontVt* vt = font->vt;
        acc += vt->width((Font*)((u8*)font + vt->adj3), ch);
    }
    return acc;
}

// The same line wrap as WrapFontString for a text reader (which handles inline codes): breaks at
// the last space or tab before the limit and returns the number of lines.
s32 WrapTextLines(TextReader* self, f32 limit)
{
    s32 lines = 1;
    f32 width = 0.0f;
    s32 newline = 10;
    s32 space = 32;
    s32 tab = 9;
    RewindTextReader(self);
    s32 ch;
    while ((ch = ReadTextChar(self)) != 0) {
        if (ch == newline) {
            width = 0.0f;
            lines++;
        } else {
            Font* font = self->font;
            const FontVt* vt = font->vt;
            width += vt->width((Font*)((u8*)font + vt->adj3), ch);
        }
        // Past the limit: break at the last space or tab of the line, or here when it has none
        if (limit != 0.0f && limit < width) {
            s8* back = (s8*)self->cur - 1;
            while (back >= (s8*)self->start) {
                if (*back == 10) {
                    break;
                }
                if (*back == space || *back == tab) {
                    width = 0.0f;
                    self->cur = (char*)back + 1;
                    lines++;
                    *back = 10;
                    break;
                }
                back--;
            }
            if (width != 0.0f) {
                *self->cur = (s8)newline;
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
    s32 newline = 10;
    RewindTextReader(self);
    f32 width = best;
    s32 ch;
    while ((ch = ReadTextChar(self)) != 0) {
        if (ch == newline) {
            best = (width >? best);
            width = 0.0f;
        } else {
            Font* font = self->font;
            const FontVt* vt = font->vt;
            width += vt->width((Font*)((u8*)font + vt->adj3), ch);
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
// lines from the layout's alignment (left, centred or right horizontally, top, middle or bottom
// vertically) and draws each character with its font and colour.
void DrawAlignedText(TextReader* self, TextBoxLayout* layout, Vec4U* clip, PacketWriter* writer)
{
    f32 lineWidths[64];
    LayoutRgba color;
    s32 first = 1;
    s32 n = 0;
    f32 top;
    f32 left;
    s32 c;
    // First pass: each line's width
    FillMemory(lineWidths, 0, 0x100);
    RewindTextReader(self);
    while ((c = ReadTextChar(self)) != 0) {
        if (c == 10) {
            n++;
        } else {
            lineWidths[n] += self->font->Width(c);
        }
    }
    // The first line's top from the vertical alignment
    c = (s32)layout->verticalAlign;
    if (c == TEXT_ALIGN_START) {
        top = layout->y;
    } else {
        f32 total = (f32)(n + 1) * ((f32)self->defaultFont->height * self->defaultFont->sy);
        if (c == TEXT_ALIGN_END)
            top = (layout->y + layout->h) - total;
        else
            top = layout->y + (layout->h - total) * 0.5f;
    }
    // Second pass: draw, starting each line from the horizontal alignment of its width; a font
    // change in the text flushes what the previous font drew
    color = layout->color;
    SetTextDefaultColor(self, &color);
    Font* started = 0;
    f32 half = 0.5f;
    RewindTextReader(self);
    f32* lineWidthCursor = lineWidths;
    while ((n = ReadTextChar(self)) != 0) {
        if (n == 10) {
            first = 1;
            lineWidthCursor++;
            top += (f32)self->defaultFont->height * self->defaultFont->sy;
            continue;
        }
        if (first) {
            if (layout->horizontalAlign == TEXT_ALIGN_START) {
                left = layout->x;
            } else {
                f32 lineWidth = *lineWidthCursor;
                if (layout->horizontalAlign == TEXT_ALIGN_END)
                    left = (layout->x + layout->w) - lineWidth;
                else
                    left = layout->x + (layout->w - lineWidth) * half;
            }
            first = 0;
        }
        if (started == 0) {
            self->font->Begin(clip, writer);
            started = self->font;
        } else if (self->fontChanged != 0) {
            self->font->Flush(writer);
            self->fontChanged = 0;
        }
        left += self->font->Draw(left, top, n, self->colorBits, writer);
    }
    self->font->End(clip, writer);
}

// Uploads the images of every loaded font through one bump allocator.
void UploadAllFontImages(void)
{
    u8 allocator[16];
    InitBumpAllocator((BumpAllocator*)allocator, 0x1400, 0x1E00);
    for (s32 i = 0; i < g_fontCount; i++) {
        UploadFontImages(&g_fontRecords[i], allocator);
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
