// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Draws the striped banner with its waving colour fringes (PAL: the state, spin and palette sit
// at 0x570, 0x598 and 0x5AC, and the screen is PAL's 512 lines high).
void GetTextPanelCenter(PalCaptionBox* self, f32* x, f32* y);

void DrawTextPanelCenterFrame(PalCaptionBox* self, PacketWriter* gs)
{
    PanelColor c0;
    PanelColor c1;
    f32 k;
    PadRecord* pad;
    u8 alpha;
    f32 posX;
    f32 posY;
    f32 scale;
    f32 offX;
    f32 offY;

    BeginGifTag(gs, 0, 1, 0xE);
    AddGifRegisterWrite(gs, 0x47, 0x31001);
    AddGifRegisterWrite(gs, 0x42, 0x44);
    AddGifRegisterWrite(gs, 0x40, 0xBE0004027F0000);

    // The spin turns faster while the second stick is pushed up or down (backward when down).
    pad = (g_padRouting & 2) ? &g_padRecord : &g_blankPadRecord;
    k = 3.0f;
    if (0.0f < pad->secondStickY) {
        k = 6.0f;
    } else if (pad->secondStickY < 0.0f) {
        k = -6.0f;
    }
    self->spin = WrapAngle(self->spin + g_frameDt * k);

    // The palette's two colours, more opaque the more the camera zooms.
    alpha = (s32)(g_camera->targetController.zoomFraction * 24.999f) + 0x30;
    switch (self->palette) {
    case 0:
        if (self->state == 5) {
            PanelColor t = g_panelPalette0ActiveColorA;
            t.a = alpha;
            c0 = t;
            t = g_panelPalette0ActiveColorB;
            t.a = alpha;
            c1 = t;
        } else {
            PanelColor t = (*(PanelColor*)&g_arcTickColorTo);
            t.a = alpha;
            c0 = t;
            t = (*(PanelColor*)&g_arcTickColorFrom);
            t.a = alpha;
            c1 = t;
        }
        break;
    case 1: {
        PanelColor t = g_panelPalette1ColorA;
        t.a = alpha;
        c0 = t;
        t = g_panelPalette1ColorB;
        t.a = alpha;
        c1 = t;
        break;
    }
    case 2: {
        PanelColor t = g_panelPalette2ColorA;
        t.a = alpha;
        c0 = t;
        t = g_panelPalette2ColorB;
        t.a = alpha;
        c1 = t;
        break;
    }
    }

    // The frame grows with the zoom.
    GetTextPanelCenter(self, &posX, &posY);
    scale = g_camera->targetController.zoomFraction + 1.0f;

    {
        f32 step = 1.0f / 24.0f;
        f32 period = 256.0f;
        f32 wide = 512.0f;
        f32 s = CenterFrameMath::Wave(-8.0f, period, self->spin);
        PanelColor colA = CenterFrameMath::Lerp(c0, c1, 0.5f - s * 0.5f);
        s = CenterFrameMath::Wave(-18.0f, period, self->spin);
        PanelColor colB = CenterFrameMath::Lerp(c0, c1, 0.5f - s * 0.5f);
        f32 left = posX - scale * 35.0f;
        f32 right = left + scale * 70.0f;
        f32 u;
        s32 i;

        // The upper band, along curve C, in two colours of the wave.
        BeginGifTag(gs, 0x4C, 2, 0x41);

        AddGifRgbaEntry(gs, *(u32*)&colB);
        AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(left), PalScreenToGs::Y(posY + scale * -8.0f), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&colA);
        AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(left), PalScreenToGs::Y(posY + scale * -3.0f), 0, 0);
        u = step;
        for (i = 1; i < 24; i++) {
            f32 x = left + scale * u * 70.0f;
            f32 y;
            f32 y2;
            u += step;
            y = posY + scale * EvalCurveSpan(&g_panelEdgeCurveC, i);
            y2 = y + scale * 5.0f;
            AddGifRgbaEntry(gs, *(u32*)&colB);
            AddGifXyzfEntry(gs, PalScreenToGs::X(x), PalScreenToGs::Y(y), 0, 0);
            AddGifRgbaEntry(gs, *(u32*)&colA);
            AddGifXyzfEntry(gs, PalScreenToGs::X(x), PalScreenToGs::Y(y2), 0, 0);
        }
        AddGifRgbaEntry(gs, *(u32*)&colB);
        AddGifXyzfEntry(gs, PalScreenToGs::X(right), PalScreenToGs::Y(posY + scale * -8.0f), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&colA);
        AddGifXyzfEntry(gs, PalScreenToGs::X(right), PalScreenToGs::Y(posY + scale * -4.0f), 0, 0);

        // The lower band, mirrored.
        AddGifRgbaEntry(gs, *(u32*)&colB);
        AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(left), PalScreenToGs::Y(posY - scale * -8.0f), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&colA);
        AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(left), PalScreenToGs::Y(posY - scale * -3.0f), 0, 0);
        u = step;
        for (i = 1; i < 24; i++) {
            f32 x = left + scale * u * 70.0f;
            f32 y;
            f32 y2;
            u += step;
            y = posY - scale * EvalCurveSpan(&g_panelEdgeCurveC, i);
            y2 = y - scale * 5.0f;
            AddGifRgbaEntry(gs, *(u32*)&colB);
            AddGifXyzfEntry(gs, PalScreenToGs::X(x), PalScreenToGs::Y(y), 0, 0);
            AddGifRgbaEntry(gs, *(u32*)&colA);
            AddGifXyzfEntry(gs, PalScreenToGs::X(x), PalScreenToGs::Y(y2), 0, 0);
        }
        AddGifRgbaEntry(gs, *(u32*)&colB);
        AddGifXyzfEntry(gs, PalScreenToGs::X(right), PalScreenToGs::Y(posY - scale * -8.0f), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&colA);
        AddGifXyzfEntry(gs, PalScreenToGs::X(right), PalScreenToGs::Y(posY - scale * -4.0f), 0, 0);

        // The tick strokes: 64 pairs out to the sides and 32 pairs up and down, each coloured by
        // the wave at its place.
        if (self->state != 5) {
            s32 n;

            offX = 41.0f;
            offY = -5.0f;
            BeginGifTag(gs, 0xC6, 5, 0x44441);
            for (n = 0; n < 64; n++) {
                f32 px, py;
                f32 s = CenterFrameMath::Wave(offX, wide, self->spin);
                px = posX + scale * offX;
                py = posY + scale * offY;
                PanelColor col = CenterFrameMath::Lerp(c0, c1, 0.5f - s * 0.5f);
                AddGifRgbaEntry(gs, *(u32*)&col);
                AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(px), PalScreenToGs::Y(py), 0, 0);
                AddGifXyzfEntry(gs, PalScreenToGs::X(px + scale * 2.0f), PalScreenToGs::Y(py + scale * 10.0f), 0, 0);
                py = posY + scale * offY;
                px = posX - scale * offX;
                AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(px), PalScreenToGs::Y(py), 0, 0);
                AddGifXyzfEntry(gs, PalScreenToGs::X(px - scale * 2.0f), PalScreenToGs::Y(py + scale * 10.0f), 0, 0);
                offX += 8.0f;
            }

            offX = -5.0f;
            offY = 24.0f;
            for (n = 0; n < 32; n++) {
                f32 px, py;
                f32 s = CenterFrameMath::Wave(offY, period, self->spin);
                px = posX + scale * offX;
                py = posY + scale * offY;
                PanelColor col = CenterFrameMath::Lerp(c0, c1, 0.5f - s * 0.5f);
                AddGifRgbaEntry(gs, *(u32*)&col);
                AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(px), PalScreenToGs::Y(py), 0, 0);
                AddGifXyzfEntry(gs, PalScreenToGs::X(px + scale * 10.0f), PalScreenToGs::Y(py + scale * 2.0f), 0, 0);
                py = posY - scale * offY;
                px = posX + scale * offX;
                AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(px), PalScreenToGs::Y(py), 0, 0);
                AddGifXyzfEntry(gs, PalScreenToGs::X(px + scale * 10.0f), PalScreenToGs::Y(py - scale * 2.0f), 0, 0);
                offY += 8.0f;
            }
        }
    }

    BeginGifTag(gs, 0, 1, 0xE);
    AddGifRegisterWrite(gs, 0x40, 0xFF0000027F0000);
}
