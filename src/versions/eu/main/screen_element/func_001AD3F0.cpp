// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
#include "gs_registers.h"
// PAL's DrawMessageElement: the copied caption's text with a slide-in offset while it announces
// (0x974); when it does not, a translucent backdrop box first. The Binocucom screen and the map
// screen's list are read in PAL's layout; the screen is PAL's 512 lines high and the layout has a
// fourth word (func_eu_001374E0).
struct PalMessageLayout;
void SetTextLayoutVerticalPlacement(PalMessageLayout* out, s32 v);
// PAL's layout (PalLayoutBuilder) with PAL's setter of its vertical alignment.
struct PalMessageLayout : PalLayoutBuilder {
    void SetVerticalPlacement(s32 v) { SetTextLayoutVerticalPlacement(this, v); }
};
extern f32 g_letterboxBlend;
void DrawWrappedAlignedText(PalTextReader* reader, PalMessageLayout* out, s32 zero, void* d);

void DrawMessageElement(PalCopiedTextCaption* self)
{
    S32P textColor;
    PalMessageLayout layout;
    S32P color;
    f32 fade;
    f32 dropY;
    f32 textScale;
    if (self->text[0] == 0) {
        return;
    }
    // Hidden under the Binocucom's view
    PalBinocucomScreen* binocucom = (PalBinocucomScreen*)&g_binocucomScreen;
    if (binocucom->mode != 0) {
        if ((u32)(binocucom->state - BINOCUCOM_STATE_LOOK) < 2) {
            return;
        }
    }
    // An announcement drops with the letterbox's bar; a message fades with its blend
    if (self->announce != 0) {
        fade = 1.0f;
        dropY = (fade - g_letterboxBlend) * PAL_LETTERBOX_HEIGHT;
    } else {
        fade = self->blend;
        dropY = 0.0f;
    }
    // the element's color with its alpha scaled by the fade
    textColor = self->colorWord;
    ColorAlpha(&textColor) = (u8)((f32)ColorAlpha(&textColor) * fade);
    f32 width = self->w;
    f32 height = self->h;
    s32 colorBits = textColor.v;
    layout.Pos(self->shownX, self->shownY + dropY);
    layout.Size(width, height);
    color.v = colorBits;
    layout.Color(&color.v);
    layout.SetHorizontalAlign(TEXT_ALIGN_START);
    layout.SetVerticalAlign(TEXT_ALIGN_START);
    layout.SetVerticalPlacement(0);
    // A message sits on a translucent black bar along the bottom, the letterbox's height (unfaded
    // over a map page of the warp menu)
    if (self->announce == 0) {
        PacketWriter* gs = &g_gsPacketWriter;
        f32 barFade = fade;
        PalWarpPageList* mapScreens = (PalWarpPageList*)&g_mapScreenList;
        if (mapScreens->open != 0 && mapScreens->current != 0 && mapScreens->current->mode == 2) {
            barFade = 1.0f;
        }
        ((u8*)&color)[0] = 0;
        ((u8*)&color)[1] = 0;
        ((u8*)&color)[2] = 0;
        ColorAlpha(&color) = (u8)(barFade * 64.0f);
        f32 barTop = dropY + PAL_SCREEN_HEIGHT - PAL_LETTERBOX_HEIGHT;
        BeginGifTag(gs, GS_PRIM_SPRITE | GS_PRIM_BLEND, 5, GIF_REGS5(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2));
        AddGifRegisterWrite(gs, GS_TEST_1, GS_TEST(0, GS_ATEST_NEVER, 0, 0, 0, 0, 1, GS_ZTEST_ALWAYS));
        AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
        AddGifRgbaEntry(gs, color.v);
        AddGifXyzfEntry(gs, PalScreenToGs::X(0.0f), PalScreenToGs::Y(barTop), 0xFFFFFF0, 0);
        AddGifXyzfEntry(gs, PalScreenToGs::X(640.0f), PalScreenToGs::Y(PAL_SCREEN_HEIGHT), 0xFFFFFF0, 0);
    }
    textScale = self->scale;
    PushFontScale(self->font, textScale, textScale);
    PalTextReader reader(self->text, self->font, 0);
    DrawWrappedAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
    PopFontScale(self->font);
}
