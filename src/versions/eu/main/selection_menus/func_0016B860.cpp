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
    S32P boxColor;
    PalCaptionLayout layout;
    S32P color;
    PalTextReader reader;

    if (self->node != 0 && self->text[0] != 0) {
        // The box, faded by the element's blend (byte 3 is the alpha).
        boxColor = self->colorWord;
        FadeColorAlpha(&boxColor, self->blend);
        f32 width = self->w;
        f32 height = self->h;
        s32 boxColorBits = boxColor.v;
        layout.Pos(self->x, self->y);
        layout.Size(width, height);
        color.v = boxColorBits;
        layout.Color(&color.v);
        layout.SetHorizontalAlign(0);
        layout.SetVerticalAlign(1);
        layout.SetVerticalPlacement(1);

        // The frame, its colour faded for the draw and then put back.
        FrameStyle* frame = self->frame;
        if (frame != 0) {
            color = *(S32P*)&frame->color;
            // Written out, as US.
            ((u8*)&frame->color)[3] = (u8)((f32)((u8*)&frame->color)[3] * self->blend);
            CaptionDrawer::Draw(self->frame, &layout, &g_gsPacketWriter);
            *(S32P*)&self->frame->color = color;
        }
        // The text, pulsing between 0.9 and 1 of its scale: pulse = sin(10 t) / 2 + 1/2, scale
        // factor = lerp(0.9, 1, pulse).
        f32 sine = Sine(g_elapsedTime * 10.0f);
        f32 pulse = sine * 0.5f + 0.5f;
        f32 factor = (1.0f - pulse) * 0.9f + pulse;
        f32 scale = self->scale * factor;
        PushFontScale(self->font, scale, scale);
        InitWideTextReader(&reader, self->text, self->font, 0);
        layout.Draw(&reader, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}
