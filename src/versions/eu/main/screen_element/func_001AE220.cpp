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
    LayoutBuilder layout;
    S32P pulsingColor;
    S32P color;
    PalTextReader reader;
    PalTextLines* lines = &self->lines;

    f32 pulse = Sine(g_elapsedTime * 3.0f);
    pulsingColor = self->colorWord;
    ((u8*)&pulsingColor)[3] = (u8)(s32)((pulse * 0.5f + 0.5f) * 255.0f);
    f32 shown = D_eu_0027A42C <? self->blend;
    f32 hidden = 1.0f - shown;
    f32 width = self->w;
    f32 height = self->h;
    s32 colorBits = pulsingColor.v;
    layout.Pos(hidden * self->hiddenX + shown * self->shownX, hidden * self->hiddenY + shown * self->shownY);
    layout.Size(width, height);
    color.v = colorBits;
    layout.Color(&color.v);
    // PAL's layout: the line record, then the horizontal alignment (right), then the vertical
    layout.SetHorizontalAlign((s32)lines);
    layout.SetVerticalAlign(TEXT_ALIGN_END);
    SetTextLayoutVerticalPlacement(&layout, TEXT_ALIGN_START);
    if (self->frame != 0) {
        StyleDrawerBuilder::Draw(self->frame, &layout, D_eu_00263590);
    }
    PushFontScale(self->font, self->scale, self->scale);
    InitWideTextReader(&reader, &self->text[0], self->font, 0);
    DrawWrappedAlignedText(&reader, &layout, 0, D_eu_00263590);
    PopFontScale(self->font);
}
