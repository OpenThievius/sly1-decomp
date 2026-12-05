// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Draws the selection caption: its frame and, scaled by a pulsing factor, its 16-bit text through
// PAL's text reader and layout.
f32 Sine(f32 x);

PalTextReader* InitWideTextReader(PalTextReader* out, const void* text, Font* font, s32 zero);
void DrawWrappedAlignedText(PalTextReader* reader, TextBoxLayout* layout, s32 zero, PacketWriter* gs);
void SetTextLayoutVerticalPlacement(TextBoxLayout* out, s32 v);
// PAL's layout (PalLayoutBuilder), with PAL's setter of its vertical alignment and its draw.
struct PalCaptionLayout : PalLayoutBuilder {
    void SetVerticalPlacement(s32 v) { SetTextLayoutVerticalPlacement(this, v); }
    void Draw(PalTextReader* reader, s32 z, PacketWriter* gs) { DrawWrappedAlignedText(reader, this, z, gs); }
};

void DrawSelectionCaption(PalObjectScreenCaption* self)
{
    S32P frameColor;
    PalCaptionLayout out;
    S32P slot;
    PalTextReader loc;

    if (self->node != 0 && self->text[0] != 0) {
        // The frame, faded by the element's blend.
        frameColor = self->colorWord;
        ((u8*)&frameColor)[3] = (u8)((f32)((u8*)&frameColor)[3] * self->blend);
        f32 p = self->w;
        f32 q = self->h;
        s32 held = frameColor.v;
        out.Pos(self->x, self->y);
        out.Size(p, q);
        slot.v = held;
        out.Color(&slot.v);
        out.SetHorizontalAlign(0);
        out.SetVerticalAlign(1);
        out.SetVerticalPlacement(1);

        FrameStyle* h = self->frame;
        if (h != 0) {
            slot = *(S32P*)&h->color;
            ((u8*)&h->color)[3] = (u8)((f32)((u8*)&h->color)[3] * self->blend);
            CaptionDrawer::Draw(self->frame, &out, &g_gsPacketWriter);
            *(S32P*)&self->frame->color = slot;
        }
        // The text, pulsing between 0.9 and 1 of its scale.
        f32 r = Sine(g_elapsedTime * 10.0f);
        f32 t = r * 0.5f + 0.5f;
        f32 k = (1.0f - t) * 0.9f + t;
        f32 v = self->scale * k;
        PushFontScale(self->font, v, v);
        InitWideTextReader(&loc, self->text, self->font, 0);
        out.Draw(&loc, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}
