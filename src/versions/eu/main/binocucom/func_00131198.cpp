// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the Binocucom screen's fields 0x28C later (the compass font at 0x59C, the frame cell at 0x520, the
// state at 0x570, the bands' packet at 0x5A4, the sequence at 0x5B0); the compass points are text ids,
// read into a text reader (0xC0 bytes) and measured from it, the widest starting from 0; and
// the bands sit lower and are scaled for PAL's 512 lines.
void SetupScreenElementText(PalScreenElement* self);
void ClearBinocucomScreen(PalBinocucomScreen* self);
void SetBinocucomState(PalBinocucomScreen* self, s32 mode);
void InitTextReaderFromTextTable(PalTextReader* out, s32 id, Font* font, s32 zero);
f32 SumTextWidth(PalTextReader* reader);

void SetupBinocucomScreen(PalBinocucomScreen* self)
{
    // Two smaller clones of the font, and the frame style when its font is loaded.
    SetupScreenElementText(self);
    ClearBinocucomScreen(self);
    f32 sy = 0.8f;
    Font* small = self->font->Clone(0.7f, sy);
    self->compassFont = small;
    small->useTestWord = 1;
    small->testWord = 0x3F001;
    self->font = self->font->Clone(0.75f, sy);
    if (IsFontLoaded(2) != 0) {
        self->frame = &g_binocucomTextFrameStyle;
        self->frame->font = GetFontById(2);
    }
    g_binocucomCompassLabelWidth = 0.0f;
    for (u32 i = 0; i < 8; i++) {
        PalTextReader reader;
        InitTextReaderFromTextTable(&reader, ((s32*)g_binocucomCompassPoints)[i], self->compassFont, 0);
        g_binocucomCompassLabelWidth = SumTextWidth(&reader) >? g_binocucomCompassLabelWidth;
    }
    self->state = -1;
    self->sequence = 0;
    SetBinocucomState(self, BINOCUCOM_STATE_OFF);
    // The GS packet of the darkened bands, in the mask colour: one from the top of the screen down
    // to the top notched edge, one from the bottom up to the bottom notched edge.
    PushBackMemoryMark();
    f32 step = 1.0f / 24.0f;
    PacketWriter gs;
    InitGifPacket(&gs);
    UsePacketBufferMemory(&gs, 0x800, AllocateBackMemory(0x8000));
    BeginGifTag(&gs, 0, 3, 0x1EE);
    AddGifRegisterWrite(&gs, 0x47, 0x70000);
    AddGifRegisterWrite(&gs, 0x42, 0x44);
    BinocucomColor c = g_binocucomMaskColor;
    c.a = 0x60;
    AddGifRgbaEntry(&gs, *(u32*)&c);
    BeginGifTag(&gs, 0x44, 1, 4);
    InitNotchedEdge(&g_binocucomTopEdge, (const Parabola*)g_binocucomTopEdgeParabola, 0.171875f, 40.0f, 0x18);
    InitNotchedEdge(&g_binocucomBottomEdge, (const Parabola*)g_binocucomBottomEdgeParabola, 0.171875f, -60.0f, 0x18);
    InitNotchedEdge(&g_binocucomReticleEdge, (const Parabola*)g_binocucomReticleParabola, 0.2857143f, 8.0f, 0x18);
    s32 i;
    f32 t;
    AddGifXyzfNoDrawEntry(&gs, 0x6C00, 0x7800, 0x0FFFFFF0, 0);
    AddGifXyzfNoDrawEntry(&gs, 0x6C00, 0x7ABB, 0x0FFFFFF0, 0);
    for (t = step, i = 1; i < 24; i++) {
        f32 u = t * 640.0f;
        f32 y = EvaluateNotchedEdge(&g_binocucomTopEdge, i);
        t += step;
        s32 x = (s32)((u + 1728.0f) * 16.0f);
        AddGifXyzfEntry(&gs, x, 0x7800, 0x0FFFFFF0, 0);
        AddGifXyzfEntry(&gs, x, (s32)((y * 0.546296298f + 1920.0f) * 16.0f), 0x0FFFFFF0, 0);
    }
    AddGifXyzfEntry(&gs, 0x9400, 0x7800, 0x0FFFFFF0, 0);
    AddGifXyzfEntry(&gs, 0x9400, 0x7ABB, 0x0FFFFFF0, 0);
    AddGifXyzfNoDrawEntry(&gs, 0x6C00, 0x8800, 0x0FFFFFF0, 0);
    AddGifXyzfNoDrawEntry(&gs, 0x6C00, 0x80C2, 0x0FFFFFF0, 0);
    t = 1.0f / 24.0f;
    for (i = 1; i < 24; i++) {
        f32 u = t * 640.0f;
        f32 y = EvaluateNotchedEdge(&g_binocucomBottomEdge, i);
        t += step;
        s32 x = (s32)((u + 1728.0f) * 16.0f);
        AddGifXyzfEntry(&gs, x, 0x8800, 0x0FFFFFF0, 0);
        AddGifXyzfEntry(&gs, x, (s32)((y * 0.546296298f + 1920.0f) * 16.0f), 0x0FFFFFF0, 0);
    }
    AddGifXyzfEntry(&gs, 0x9400, 0x8800, 0x0FFFFFF0, 0);
    AddGifXyzfEntry(&gs, 0x9400, 0x80C2, 0x0FFFFFF0, 0);
    DetachPacketBufferCopy(&gs, &self->lensMaskQwc, 0, &self->lensMaskPacket, 0x15);
    PopBackMemoryMark();
}
