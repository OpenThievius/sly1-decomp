// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: fields moved (+0x310), 16-bit text at +8, extra func_eu_001374E0 call, PAL-only name lookup
// DrawFontString and the text after the first character drawn through func_eu_0015DCB8 and
// func_eu_0015E7E0.
void SetTextLayoutVerticalPlacement(void* out, s32 v);
void DrawFontString(Font *self, const char *str, TextBoxLayout *par, Vec4U *clip, PacketWriter *s);
void InitWideTextReader(PalTextReader* reader, u16* text, Font* font, s32 zero);
void DrawWrappedAlignedText(void* buf, void* out, s32 zero, void* d);

// Draws the timer: a frame box, the first character (a fixed glyph), then the time text after it,
// in the warning colour once the timer has warned.
void DrawTimerElement(PalTimerElement* self)
{
    PalTextBoxLayout L;
    Quad4 tag;
    S32P warn;
    PalTextReader buf;
    if (self->text[0] != 0) {
        f32 w = self->w;
        f32 h = self->h;
        s32 color = self->color;
        L.Pos(self->x, self->y);
        L.Size(w, h);
        tag.w[0] = color;
        L.Color(&tag.w[0]);
        L.SetHorizontalAlign(0);
        L.SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement(&L, 0);
        void* obj = self->frame;
        if (obj != 0) {
            Font* sub = *(Font**)obj;
            if (sub != 0) {
                const FontVt* d = sub->vt;
                // the class's this-adjustment from its vtable, not a field
                d->drawBox((Font*)((u8*)sub + d->adj9), obj, &L, &g_gsPacketWriter);
            }
        }
        f32 v = self->scale;
        u8* dp = (u8*)&g_gsPacketWriter;
        PushFontScale(self->font, v, v);
        ((u8*)&tag)[0] = 0x54;
        ((u8*)&tag)[1] = 0;
        DrawFontString(self->font, (const char*)&tag, &L, 0, (PacketWriter*)dp);
        f32 r = MeasureFontString(self->font, (const char*)&tag);
        f32 a = self->x + r;
        L.y = self->y;
        L.x = a;
        if (self->warned != 0) {
            warn = self->warnColor;
            *(S32P*)&L.color = warn;
        }
        InitWideTextReader(&buf, &self->text[1], self->font, 0);
        DrawWrappedAlignedText(&buf, &L, 0, dp);
        PopFontScale(self->font);
    }
}
