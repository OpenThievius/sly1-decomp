// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Draws the striped banner with its waving colour fringes (PAL: the state, colour phase and reticle palette sit
// at 0x570, 0x598 and 0x5AC, and the screen is PAL's 512 lines high).
void GetBinocucomReticleCenter(PalBinocucomScreen* self, f32* x, f32* y);

void DrawBinocucomReticle(PalBinocucomScreen* self, PacketWriter* gs)
{
    BinocucomColor c0;
    BinocucomColor c1;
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

    // The colour wave turns faster while the right stick is pushed up or down (backward when down).
    pad = (g_padRouting & 2) ? &g_padRecord : &g_blankPadRecord;
    k = 3.0f;
    if (0.0f < pad->secondStickY) {
        k = 6.0f;
    } else if (pad->secondStickY < 0.0f) {
        k = -6.0f;
    }
    self->colorPhase = WrapAngle(self->colorPhase + g_frameDt * k);

    // The reticle palette's two colours, more opaque the more the camera zooms.
    alpha = (s32)(g_camera->targetController.zoomFraction * 24.999f) + 0x30;
    switch (self->reticlePalette) {
    case 0:
        if (self->state == BINOCUCOM_STATE_TURRET_SIGHT) {
            BinocucomColor t = g_binocucomReticleLightGrey;
            t.a = alpha;
            c0 = t;
            t = g_binocucomReticleWhite;
            t.a = alpha;
            c1 = t;
        } else {
            BinocucomColor t = (*(BinocucomColor*)&g_binocucomDarkBlue);
            t.a = alpha;
            c0 = t;
            t = (*(BinocucomColor*)&g_binocucomBlue);
            t.a = alpha;
            c1 = t;
        }
        break;
    case 1: {
        BinocucomColor t = g_binocucomReticleDarkYellow;
        t.a = alpha;
        c0 = t;
        t = g_binocucomReticleYellow;
        t.a = alpha;
        c1 = t;
        break;
    }
    case 2: {
        BinocucomColor t = g_binocucomReticleDarkRed;
        t.a = alpha;
        c0 = t;
        t = g_binocucomReticleOrange;
        t.a = alpha;
        c1 = t;
        break;
    }
    }

    // The reticle grows with the zoom.
    GetBinocucomReticleCenter(self, &posX, &posY);
    scale = g_camera->targetController.zoomFraction + 1.0f;

    {
        f32 step = 1.0f / 24.0f;
        f32 period = 256.0f;
        f32 wide = 512.0f;
        f32 s = ScreenMath::Wave(-8.0f, period, self->colorPhase);
        BinocucomColor colA = ScreenMath::Lerp(c0, c1, 0.5f - s * 0.5f);
        s = ScreenMath::Wave(-18.0f, period, self->colorPhase);
        BinocucomColor colB = ScreenMath::Lerp(c0, c1, 0.5f - s * 0.5f);
        f32 left = posX - scale * 35.0f;
        f32 right = left + scale * 70.0f;
        f32 u;
        s32 i;

        // The upper bracket, along the reticle's notched edge, in two colours of the wave.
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
            y = posY + scale * EvaluateNotchedEdge(&g_binocucomReticleEdge, i);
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

        // The lower bracket, mirrored.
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
            y = posY - scale * EvaluateNotchedEdge(&g_binocucomReticleEdge, i);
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
        if (self->state != BINOCUCOM_STATE_TURRET_SIGHT) {
            s32 n;

            offX = 41.0f;
            offY = -5.0f;
            BeginGifTag(gs, 0xC6, 5, 0x44441);
            for (n = 0; n < 64; n++) {
                f32 px, py;
                f32 s = ScreenMath::Wave(offX, wide, self->colorPhase);
                px = posX + scale * offX;
                py = posY + scale * offY;
                BinocucomColor col = ScreenMath::Lerp(c0, c1, 0.5f - s * 0.5f);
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
                f32 s = ScreenMath::Wave(offY, period, self->colorPhase);
                px = posX + scale * offX;
                py = posY + scale * offY;
                BinocucomColor col = ScreenMath::Lerp(c0, c1, 0.5f - s * 0.5f);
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
