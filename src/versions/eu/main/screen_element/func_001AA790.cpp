// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's DrawScreenElementText: builds the layout from the element's fields (0x310 later than US's),
// lets the frame object at 0x520 draw behind it through a virtual call, scales the font and draws
// the 16-bit text through PAL's reader and the line record at 0x408.

void SetTextLayoutVerticalPlacement(void* out, s32 v);
void InitWideTextReader(void* buf, void* name, void* p, s32 zero);
void DrawWrappedAlignedText(void* buf, void* out, s32 zero, void* d);
extern u8 D_eu_00263590[];
// The layout and, after it, the word its colour is passed through.
struct PalElementTextLayout {
    PalTextBoxLayout box;       // 0x00
    s32 color;                  // 0x20
};

void DrawScreenElementText(PalScreenElement* self)
{
    PalElementTextLayout L;
    PalTextReader buf;
    if (self->text[0] != 0) {
        PalTextLines* rt = &self->lines;
        f32 w = self->w;
        f32 h = self->h;
        s32 color = self->color;
        L.box.Pos(self->x, self->y);
        L.box.Size(w, h);
        L.color = color;
        L.box.Color(&L.color);
        L.box.SetHorizontalAlign((s32)rt);
        L.box.SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement(&L, 0);
        void* obj = self->frame;
        if (obj != 0) {
            Font* sub = *(Font**)obj;
            if (sub != 0) {
                const FontVt* d = sub->vt;
                d->drawBox((Font*)((u8*)sub + d->adj9), obj, &L, D_eu_00263590);
            }
        }
        f32 v = self->scale;
        PushFontScale(self->font, v, v);
        InitWideTextReader(&buf, self->text, self->font, 0);
        DrawWrappedAlignedText(&buf, &L, 0, D_eu_00263590);
        PopFontScale(self->font);
    }
}
