// SPDX-License-Identifier: CC0-1.0
// PAL: key is an unsigned 16-bit glyph, 576-line screen (468.6 limit, 0.5463 scale, 1920 offset)
FontGlyph* FindFontGlyph(Font* self, u16 key);
extern s32 D_eu_00263564;
extern s32 D_eu_00263568;

void DrawFontGlyphTurned(Font* self, u16 key, u32 color, PacketWriter* writer, f32 x, f32 y)
{
    FontGlyph* glyph = FindFontGlyph(self, key);
    if (glyph != 0) {
        s32 shift = (s32)((self->texWordU >> 30) & 0xF);
        s32 texHeight = 1 << shift;
        f32 drawHeight = (f32)self->height * self->sy;
        f32 drawWidth = (f32)glyph->w * self->sx;
        f32 right = x + drawHeight;
        f32 bottom = y + drawWidth;
        if (0.0f <= right && x <= 640.0f && 0.0f <= bottom && y <= 468.61017f) {
            // The texture's corners, moved by half a texel
            s32 u0 = (glyph->u << 4) + D_eu_00263564;
            s32 v0 = ((texHeight - glyph->v) << 4) + D_eu_00263568;
            s32 u1 = ((glyph->u + glyph->w) << 4) + D_eu_00263564;
            s32 v1 = ((texHeight - (glyph->v + self->height)) << 4) + D_eu_00263568;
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
            s32 sy = (s32)((bottom * 0.5462963f + 1920.0f) * 16.0f);
            AddGifXyzfRegListEntry(writer, sx, sy, self->drawZ, 0);
            AddGifUvRegListEntry(writer, u1, v0);
            s32 sy2 = (s32)((y * 0.5462963f + 1920.0f) * 16.0f);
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
