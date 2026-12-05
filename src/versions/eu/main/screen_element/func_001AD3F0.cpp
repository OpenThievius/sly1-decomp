// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's DrawMessageElement: the copied caption's text with a slide-in offset while it announces
// (0x974); when it does not, a translucent backdrop box first. D_eu_00275E98 is PAL's
// g_binocucomScreen, D_eu_00274868 its g_mapScreenList and D_eu_0027939C its D_0027240C; the
// screen is PAL's 512 lines high and the layout has a fourth word (func_eu_001374E0).
struct PalMessageLayout;
void SetTextLayoutVerticalPlacement(PalMessageLayout* out, s32 v);
// PAL's layout (PalLayoutBuilder) with PAL's setter of its vertical alignment.
struct PalMessageLayout : PalLayoutBuilder {
    void SetVerticalPlacement(s32 v) { SetTextLayoutVerticalPlacement(this, v); }
};
extern PalBinocucomScreen D_eu_00275E98;
extern PalWarpPageList D_eu_00274868;
extern f32 D_eu_0027939C;
extern u8 D_eu_00263590[];
void InitWideTextReader(PalTextReader* reader, u16* text, Font* font, s32 zero);
void DrawWrappedAlignedText(PalTextReader* reader, PalMessageLayout* out, s32 zero, void* d);

void DrawMessageElement(PalCopiedTextCaption* self)
{
    S32P c;
    PalMessageLayout L;
    S32P slot;
    PalTextReader buf;
    f32 phase;
    f32 slide;
    f32 f12;
    if (self->text[0] == 0) {
        return;
    }
    // Hidden under the Binocucom's view (states 1 and 2)
    if (D_eu_00275E98.mode != 0) {
        if ((u32)(D_eu_00275E98.state - 1) < 2) {
            return;
        }
    }
    // An announcement moves with the letterbox; a message fades with its blend
    if (self->announce != 0) {
        phase = 1.0f;
        slide = (phase - D_eu_0027939C) * 54.305084f;
    } else {
        phase = self->blend;
        slide = 0.0f;
    }
    c = self->colorWord;
    ((u8*)&c)[3] = (u8)((f32)((u8*)&c)[3] * phase);
    f32 w = self->w;
    f32 h = self->h;
    s32 s0v = c.v;
    L.Pos(self->shownX, self->shownY + slide);
    L.Size(w, h);
    slot.v = s0v;
    L.Color(&slot.v);
    L.SetHorizontalAlign(0);
    L.SetVerticalAlign(0);
    L.SetVerticalPlacement(0);
    // A message sits on a translucent black bar along the bottom (unfaded over a map page)
    if (self->announce == 0) {
        PacketWriter* ctx = (PacketWriter*)D_eu_00263590;
        f32 a = phase;
        if (D_eu_00274868.open != 0 && D_eu_00274868.current != 0 && D_eu_00274868.current->mode == 2) {
            a = 1.0f;
        }
        f32 y = 468.61017f;
        y += slide;
        ((u8*)&slot)[0] = 0;
        ((u8*)&slot)[1] = 0;
        ((u8*)&slot)[2] = 0;
        ((u8*)&slot)[3] = (u8)(a * 64.0f);
        y = y - 54.305084f;
        BeginGifTag(ctx, 0x46, 5, 0x441EE);
        AddGifRegisterWrite(ctx, 0x47, 0x30000);
        AddGifRegisterWrite(ctx, 0x42, 0x44);
        AddGifRgbaEntry(ctx, slot.v);
        y *= 0.5462963f;
        y += 1920.0f;
        y *= 16.0f;
        AddGifXyzfEntry(ctx, 0x6C00, (s32)y, 0xFFFFFF0, 0);
        AddGifXyzfEntry(ctx, 0x9400, 0x8800, 0xFFFFFF0, 0);
    }
    f12 = self->scale;
    PushFontScale(self->font, f12, f12);
    InitWideTextReader(&buf, self->text, self->font, 0);
    DrawWrappedAlignedText(&buf, &L, 0, D_eu_00263590);
    PopFontScale(self->font);
}
