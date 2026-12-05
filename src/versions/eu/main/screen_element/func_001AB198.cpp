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
    PalTextBoxLayout layout;
    S32P fadedColor;
    s32 colorWord;
    Quad4 color;
    PalTextReader reader;
    f32 fade;
    f32 width;
    f32 height;
    PalPauseMenu* pauseMenu;

    if (self->text[0] == 0) {
        return;
    }
    pauseMenu = (PalPauseMenu*)&g_pauseMenuElement;
    fade = 1.0f;
    if (pauseMenu->mode != SCREEN_ELEMENT_MODE_HIDDEN) {
        fade = pauseMenu->fade;
    }
    fadedColor = self->colorWord;
    void* lines = &self->lines;
    ((u8*)&fadedColor)[3] = (u8)(s32)(fade * 255.0f);
    colorWord = fadedColor.v;
    width = self->w;
    height = self->h;
    layout.Pos(self->x, self->y);
    layout.Size(width, height);
    color.w[0] = colorWord;
    layout.Color(&color.w[0]);
    SetTextLayoutHorizontalAlign(&layout, lines);
    layout.SetVerticalAlign(0);
    SetTextLayoutVerticalPlacement(&layout, 0);
    PushFontScale(self->font, self->scale, self->scale);
    InitWideTextReader(&reader, self->text, self->font, 0);
    DrawWrappedAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
    PopFontScale(self->font);
}
