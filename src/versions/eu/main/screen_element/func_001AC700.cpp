// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's DrawElementWithFadedFrame: the element's frame and 16-bit text, both faded by multiplying
// their alpha by the element's blend; the fields sit 0x310 later and the layout carries the line
// record at 0x408 and has a fourth word (func_eu_001374E0).
struct PalFadedFrameLayout;
void SetTextLayoutVerticalPlacement(PalFadedFrameLayout* out, s32 v);
// PAL hands the layout's word at 0x14 an object where the US build passes flags: left as the free
// function it was on that word (a 64-bit hazard for a port), not a cast to the method's s32.
void SetTextLayoutHorizontalAlign(PalFadedFrameLayout* out, void* p);
// PAL's layout (PalLayoutBuilder) with its line record and PAL's setter of its vertical alignment.
struct PalFadedFrameLayout : PalLayoutBuilder {
    void Link(void* p) { SetTextLayoutHorizontalAlign(this, p); }
    void SetVerticalPlacement(s32 f) { SetTextLayoutVerticalPlacement(this, f); }
};
// Draws a frame style's box behind a layout through its font's drawBox (US StyleDrawerBuilder).
struct PalFrameStyleDrawer {
    static void Draw(Font** h, PalFadedFrameLayout* out, void* tbl)
    {
        Font* sub = *h;
        if (sub != 0) {
            const FontVt* d = sub->vt;
            d->drawBox((Font*)((u8*)sub + d->adj9), h, (void*)out, tbl);
        }
    }
};
extern u8 D_eu_00263590[];
void InitWideTextReader(void* buf, void* name, void* p, s32 zero);
void DrawWrappedAlignedText(void* buf, PalFadedFrameLayout* out, s32 zero, void* d);

void DrawElementWithFadedFrame(PalScreenElement* self)
{
    S32P c;
    PalFadedFrameLayout L;
    if (self->text[0] != 0) {
        PalTextLines* link = &self->lines;
        c = self->colorWord;
        ((u8*)&c)[3] = (u8)((f32)((u8*)&c)[3] * self->blend);
        f32 w = self->w;
        f32 h = self->h;
        s32 held = c.v;
        L.Pos(self->x, self->y);
        L.Size(w, h);
        {
            S32P tag;
            tag.v = held;
            L.Color(&tag.v);
        }
        L.Link(link);
        L.SetVerticalAlign(0);
        L.SetVerticalPlacement(0);
        FrameStyle* obj = (FrameStyle*)self->frame;
        f32 v;
        if (obj != 0) {
            S32P saved = *(S32P*)&obj->color;
            ((u8*)&obj->color)[3] = (u8)((f32)((u8*)&obj->color)[3] * self->blend);
            PalFrameStyleDrawer::Draw(self->frame, &L, D_eu_00263590);
            *(S32P*)&((FrameStyle*)self->frame)->color = saved;
        }
        v = self->scale;
        PushFontScale(self->font, v, v);
        PalTextReader buf;
        InitWideTextReader(&buf, self->text, self->font, 0);
        DrawWrappedAlignedText(&buf, &L, 0, D_eu_00263590);
        PopFontScale(self->font);
    }
}
