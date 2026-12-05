// SPDX-License-Identifier: CC0-1.0
// PAL: the frame's glyph key is passed unsigned (US sign-extends it).
void DrawFontFrame(Font* self, FrameStyle* style, TextBoxLayout* layout, PacketWriter* writer)
{
    FontGlyph* glyph = FindFontGlyph(self, (u8)style->glyph);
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
