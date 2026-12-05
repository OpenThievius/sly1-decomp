// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's DrawPromptElement (US DrawPromptElement): the element's fields 0x310 further on for its wide
// text, the layout linked to the record at +0x408 with the alignments one setter later and the
// extra func_eu_001374E0 call, and the text drawn through PAL's func_eu_0015DCB8 and
// func_eu_0015E7E0. D_eu_0027A42C is PAL's g_elementBlendLimit (the blend's upper limit).
extern u8 D_eu_00263590[];
extern f32 D_eu_0027A42C;
void SetTextLayoutVerticalPlacement(void* out, s32 v);
void InitWideTextReader(void* buf, void* name, void* p, s32 zero);
void DrawWrappedAlignedText(void* buf, void* out, s32 zero, void* d);

void DrawPromptElement(PalPromptElement* self)
{
    LayoutBuilder out;
    S32P tmp;
    S32P slot;
    PalTextReader loc;
    PalTextLines* link = &self->lines;

    f32 s = Sine(g_elapsedTime * 3.0f);
    tmp = self->colorWord;
    ((u8*)&tmp)[3] = (u8)(s32)((s * 0.5f + 0.5f) * 255.0f);
    f32 t = D_eu_0027A42C <? self->blend;
    f32 u = 1.0f - t;
    f32 w = self->w;
    f32 h = self->h;
    s32 held = tmp.v;
    out.Pos(u * self->hiddenX + t * self->shownX, u * self->hiddenY + t * self->shownY);
    out.Size(w, h);
    slot.v = held;
    out.Color(&slot.v);
    out.SetHorizontalAlign((s32)link);
    out.SetVerticalAlign(2);
    SetTextLayoutVerticalPlacement(&out, 0);
    if (self->frame != 0) {
        StyleDrawerBuilder::Draw(self->frame, &out, D_eu_00263590);
    }
    PushFontScale(self->font, self->scale, self->scale);
    InitWideTextReader(&loc, &self->text[0], self->font, 0);
    DrawWrappedAlignedText(&loc, &out, 0, D_eu_00263590);
    PopFontScale(self->font);
}
