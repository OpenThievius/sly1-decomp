// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: draws the 16-bit text with its line record set on the layout, and the 50 Hz offsets.
// D_eu_0027939C is US D_0027240C, at an address the tools do not pair.
extern f32 D_eu_0027939C;
void SetTextLayoutVerticalPlacement(TextBoxLayout* out, s32 flag);
// PAL hands the layout's word at 0x14 an address where the US build passes flags: left as the free
// function it was on that word (a 64-bit hazard for a port), not a cast to the method's s32.
void SetTextLayoutHorizontalAlign(TextBoxLayout* out, void* lines);

// PAL's layout filled through forwarders, as LayoutBuilder's are: PAL's line record and its
// vertical alignment.
struct PalFrameLayout : PalLayoutBuilder {
    void Lines(PalTextLines* lines) { SetTextLayoutHorizontalAlign(this, lines); }
    void SetVerticalPlacement(s32 flag) { SetTextLayoutVerticalPlacement(this, flag); }
};
void InitWideTextReader(PalTextReader* out, u16* text, Font* font, s32 z);
void DrawWrappedAlignedText(PalTextReader* reader, PalFrameLayout* out, s32 c, PacketWriter* packet);

// Draws the caption's 16-bit text in its frame, as US's DrawFramedText.
void DrawFramedText(PalSprintCaption* self)
{
    S32P color;
    PalFrameLayout out;
    S32P slot;
    PalTextReader loc;

    if (self->text[0] != 0) {
        PalTextLines* lines = &self->lines;
        PushFontScale(self->font, self->scale, self->scale);
        color = self->colorWord;
        ((u8*)&color)[3] = (u8)((f32)((u8*)&color)[3] * self->blend);
        f32 p = self->w;
        f32 q = self->h;
        s32 held = color.v;
        out.Pos(self->shownX, self->shownY - D_eu_0027939C * 54.305084228515625f);
        out.Size(p, q);
        slot.v = held;
        out.Color(&slot.v);
        out.Lines(lines);
        out.SetVerticalAlign(0);
        out.SetVerticalPlacement(0);

        FrameStyle* h = self->frame;
        if (h != 0) {
            slot = *(S32P*)&h->color;
            ((u8*)&h->color)[3] = (u8)((f32)((u8*)&h->color)[3] * self->blend);
            FrameFont::Draw(self->frame, &out, &g_gsPacketWriter);
            *(S32P*)&self->frame->color = slot;
        }
        InitWideTextReader(&loc, self->text, self->font, 0);
        DrawWrappedAlignedText(&loc, &out, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}
