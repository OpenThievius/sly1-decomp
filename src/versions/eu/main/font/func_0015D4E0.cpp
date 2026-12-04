// SPDX-License-Identifier: CC0-1.0
// PAL: the frame's glyph key is passed unsigned (US sign-extends it).
void DrawFontFrame(Font* self, FrameStyle* style, TextBoxLayout* r, PacketWriter* s)
{
    FontGlyph* e = FindFontGlyph(self, (u8)style->glyph);
    if (e != 0) {
        PushFontScale(style->font, style->scaleX, style->scaleY);
        f32 top = r->y;
        f32 sx = self->sx;
        f32 left = r->x;
        s32 u2i = e->u + e->w;
        f32 x2 = left + r->w + style->paddingX * sx;
        f32 cw = (f32)e->w * sx;
        f32 x1 = left - style->paddingX * sx;
        s32 sz = 1 << (s32)((self->texWordU >> 30) & 0xF);
        s32 height = self->height;
        f32 sy = self->sy;
        s32 v0i = sz - e->v;
        f32 x0 = x1 - cw;
        s32 v2i = sz - (e->v + height);
        f32 u1 = (f32)((e->u + u2i) / 2);
        f32 v1 = (f32)((v0i + v2i) / 2);
        f32 u0 = (f32)e->u;
        f32 y1 = top - style->paddingY * sy;
        f32 v0 = (f32)v0i;
        f32 x3 = x2 + cw;
        f32 y2 = top + r->h + style->paddingY * sy;
        f32 y0 = y1 - (f32)height * sy;
        f32 y3 = y2 + (f32)height * sy;
        self->vt->begin((Font*)((u8*)self + self->vt->adj4), 0, s);
        f32 v2 = (f32)v2i;
        f32 u2 = (f32)u2i;
        DrawFontQuad(self, style->color, x0, y0, x1, y1, u0, v0, u1, v1, s);
        DrawFontQuad(self, style->color, x2, y0, x3, y1, u1, v0, u2, v1, s);
        DrawFontQuad(self, style->color, x0, y2, x1, y3, u0, v1, u1, v2, s);
        DrawFontQuad(self, style->color, x2, y2, x3, y3, u1, v1, u2, v2, s);
        DrawFontQuad(self, style->color, x1, y0, x2, y1, u1, v0, u1, v1, s);
        DrawFontQuad(self, style->color, x1, y2, x2, y3, u1, v1, u1, v2, s);
        DrawFontQuad(self, style->color, x0, y1, x1, y2, u0, v1, u1, v1, s);
        DrawFontQuad(self, style->color, x2, y1, x3, y2, u1, v1, u2, v1, s);
        DrawFontQuad(self, style->color, x1, y1, x2, y2, u1, v1, u1, v1, s);
        PopFontScale(style->font);
        self->vt->end((Font*)((u8*)self + self->vt->adj7), 0, s);
    }
}
