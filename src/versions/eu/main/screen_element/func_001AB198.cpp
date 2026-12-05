// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: fields moved (+0x310), the 16-bit text at +8 and its line record at +0x408, the pause
// menu's mode and fade at 0x560/0x594, PAL-only callees, a pointer argument to SetTextLayoutHorizontalAlign and
// a 0xC0-byte reader.
void SetTextLayoutVerticalPlacement(PalTextBoxLayout* out, s32 flag);
// PAL hands the layout's word at 0x14 an object where the US build passes flags: left as the free
// function it was on that word (a 64-bit hazard for a port), not a cast to the method's s32.
void SetTextLayoutHorizontalAlign(PalTextBoxLayout* out, void* p);
void InitWideTextReader(PalTextReader* reader, u16* text, Font* font, s32 zero);
void DrawWrappedAlignedText(PalTextReader* reader, PalTextBoxLayout* out, s32 zero, PacketWriter* gs);

// Draws the counter caption's text, faded by the pause menu's fade when that is up.
void DrawCounterCaption(PalCounterCaption* self)
{
    PalTextBoxLayout out;
    S32P packed;
    s32 held;
    Quad4 col;
    PalTextReader buf;
    f32 scale;
    f32 px;
    f32 py;
    PalPauseMenu* g;

    if (self->text[0] == 0) {
        return;
    }
    g = (PalPauseMenu*)&g_pauseMenuElement;
    scale = 1.0f;
    if (g->mode != 0) {
        scale = g->fade;
    }
    packed = self->colorWord;
    void* q = &self->lines;
    ((u8*)&packed)[3] = (u8)(s32)(scale * 255.0f);
    held = packed.v;
    px = self->w;
    py = self->h;
    out.Pos(self->x, self->y);
    out.Size(px, py);
    col.w[0] = held;
    out.Color(&col.w[0]);
    SetTextLayoutHorizontalAlign(&out, q);
    out.SetVerticalAlign(0);
    SetTextLayoutVerticalPlacement(&out, 0);
    PushFontScale(self->font, self->scale, self->scale);
    InitWideTextReader(&buf, self->text, self->font, 0);
    DrawWrappedAlignedText(&buf, &out, 0, &g_gsPacketWriter);
    PopFontScale(self->font);
}
