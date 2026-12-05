// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: US's DrawBinocucomReticle with the state, colour phase and reticle palette at 0x570, 0x598
// and 0x5AC, on PAL's screen (its drawing rectangle lines 4 to 190, the full field 256 lines).
void GetBinocucomReticleCenter(PalBinocucomScreen* self, f32* x, f32* y);

void DrawBinocucomReticle(PalBinocucomScreen* self, PacketWriter* gs)
{
    BinocucomColor darkColor;
    BinocucomColor brightColor;
    f32 phaseSpeed;
    PadRecord* pad;
    u8 alpha;
    f32 centerX;
    f32 centerY;
    f32 scale;
    f32 tickX;
    f32 tickY;

    // Colour only, the drawing rectangle PAL's lines 4 to 190.
    BeginGifTag(gs, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(gs, GS_TEST_1, BINOCUCOM_TEST_COLOR_ONLY);
    AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRegisterWrite(gs, GS_SCISSOR_1, GS_SCISSOR(0, 639, 4, 190));

    // The colour wave turns faster while the right stick is pushed up or down (backward when down).
    pad = (g_padRouting & PAD_ROUTING_HUD) ? &g_padRecord : &g_blankPadRecord;
    phaseSpeed = 3.0f;
    if (0.0f < pad->secondStickY) {
        phaseSpeed = 6.0f;
    } else if (pad->secondStickY < 0.0f) {
        phaseSpeed = -6.0f;
    }
    self->colorPhase = WrapAngle(self->colorPhase + g_frameDt * phaseSpeed);

    // The reticle palette's two colours, alpha 0x30 to 0x48 as the camera zooms in: blue (grey and
    // white on the turret sight), yellow or red.
    alpha = (s32)(g_camera->targetController.zoomFraction * 24.999f) + 0x30;
    switch (self->reticlePalette) {
    case 0:
        if (self->state == BINOCUCOM_STATE_TURRET_SIGHT) {
            BinocucomColor color = g_binocucomReticleLightGrey;
            color.a = alpha;
            darkColor = color;
            color = g_binocucomReticleWhite;
            color.a = alpha;
            brightColor = color;
        } else {
            BinocucomColor color = (*(BinocucomColor*)&g_binocucomDarkBlue);
            color.a = alpha;
            darkColor = color;
            color = (*(BinocucomColor*)&g_binocucomBlue);
            color.a = alpha;
            brightColor = color;
        }
        break;
    case 1: {
        BinocucomColor color = g_binocucomReticleDarkYellow;
        color.a = alpha;
        darkColor = color;
        color = g_binocucomReticleYellow;
        color.a = alpha;
        brightColor = color;
        break;
    }
    case 2: {
        BinocucomColor color = g_binocucomReticleDarkRed;
        color.a = alpha;
        darkColor = color;
        color = g_binocucomReticleOrange;
        color.a = alpha;
        brightColor = color;
        break;
    }
    }

    // The reticle grows with the zoom, to twice its size.
    GetBinocucomReticleCenter(self, &centerX, &centerY);
    scale = g_camera->targetController.zoomFraction + 1.0f;

    {
        // A colour of the wave is the blend from the dark colour to the bright one by
        // (1 - cos) / 2, the wave 256 long (512 for the side ticks).
        f32 stepWidth = 1.0f / 24.0f;
        f32 wavelength = 256.0f;
        f32 sideWavelength = 512.0f;
        f32 wave = ColorWave::At(-8.0f, wavelength, self->colorPhase);
        BinocucomColor innerColor = BinocucomColor::Blend(darkColor, brightColor, 0.5f - wave * 0.5f);
        wave = ColorWave::At(-18.0f, wavelength, self->colorPhase);
        BinocucomColor outerColor = BinocucomColor::Blend(darkColor, brightColor, 0.5f - wave * 0.5f);
        f32 left = centerX - scale * 35.0f;
        f32 right = left + scale * 70.0f;
        f32 u;
        s32 i;

        // The upper bracket: a strip 70 wide (scaled) along the reticle's notched edge above the
        // centre, 5 thick, its outer side in one colour of the wave and its inner side in
        // another. Its ends sit at the edge's value at the sides, -8.
        BeginGifTag(gs, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_GOURAUD | GS_PRIM_BLEND, 2, GIF_REGS2(GIF_REG_RGBAQ, GIF_REG_XYZF2));

        AddGifRgbaEntry(gs, *(u32*)&outerColor);
        AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(left), PalScreenToGs::Y(centerY + scale * -8.0f), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&innerColor);
        AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(left), PalScreenToGs::Y(centerY + scale * -3.0f), 0, 0);
        u = stepWidth;
        for (i = 1; i < 24; i++) {
            f32 x = left + scale * u * 70.0f;
            f32 outerY;
            f32 innerY;
            u += stepWidth;
            outerY = centerY + scale * EvaluateNotchedEdge(&g_binocucomReticleEdge, i);
            innerY = outerY + scale * 5.0f;
            AddGifRgbaEntry(gs, *(u32*)&outerColor);
            AddGifXyzfEntry(gs, PalScreenToGs::X(x), PalScreenToGs::Y(outerY), 0, 0);
            AddGifRgbaEntry(gs, *(u32*)&innerColor);
            AddGifXyzfEntry(gs, PalScreenToGs::X(x), PalScreenToGs::Y(innerY), 0, 0);
        }
        AddGifRgbaEntry(gs, *(u32*)&outerColor);
        AddGifXyzfEntry(gs, PalScreenToGs::X(right), PalScreenToGs::Y(centerY + scale * -8.0f), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&innerColor);
        AddGifXyzfEntry(gs, PalScreenToGs::X(right), PalScreenToGs::Y(centerY + scale * -4.0f), 0, 0);

        // The lower bracket, the upper one mirrored below the centre. (The two brackets are
        // written out: one inline helper would hold the packet's and the edge's addresses in
        // registers of its own, which retail's code does not, as SetupBinocucomScreen's bands.)
        AddGifRgbaEntry(gs, *(u32*)&outerColor);
        AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(left), PalScreenToGs::Y(centerY - scale * -8.0f), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&innerColor);
        AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(left), PalScreenToGs::Y(centerY - scale * -3.0f), 0, 0);
        u = stepWidth;
        for (i = 1; i < 24; i++) {
            f32 x = left + scale * u * 70.0f;
            f32 outerY;
            f32 innerY;
            u += stepWidth;
            outerY = centerY - scale * EvaluateNotchedEdge(&g_binocucomReticleEdge, i);
            innerY = outerY - scale * 5.0f;
            AddGifRgbaEntry(gs, *(u32*)&outerColor);
            AddGifXyzfEntry(gs, PalScreenToGs::X(x), PalScreenToGs::Y(outerY), 0, 0);
            AddGifRgbaEntry(gs, *(u32*)&innerColor);
            AddGifXyzfEntry(gs, PalScreenToGs::X(x), PalScreenToGs::Y(innerY), 0, 0);
        }
        AddGifRgbaEntry(gs, *(u32*)&outerColor);
        AddGifXyzfEntry(gs, PalScreenToGs::X(right), PalScreenToGs::Y(centerY - scale * -8.0f), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&innerColor);
        AddGifXyzfEntry(gs, PalScreenToGs::X(right), PalScreenToGs::Y(centerY - scale * -4.0f), 0, 0);

        // The tick strokes, small sprites (scaled) each in the wave's colour at its place: 64
        // pairs 2 by 10, from 41 out to either side every 8, then 32 pairs 10 by 2, from 24 up
        // and down every 8.
        if (self->state != BINOCUCOM_STATE_TURRET_SIGHT) {
            s32 n;

            tickX = 41.0f;
            tickY = -5.0f;
            BeginGifTag(gs, GS_PRIM_SPRITE | GS_PRIM_BLEND | GS_PRIM_ANTIALIAS, 5, GIF_REGS5(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
            for (n = 0; n < 64; n++) {
                f32 x, y;
                f32 wave = ColorWave::At(tickX, sideWavelength, self->colorPhase);
                x = centerX + scale * tickX;
                y = centerY + scale * tickY;
                BinocucomColor color = BinocucomColor::Blend(darkColor, brightColor, 0.5f - wave * 0.5f);
                AddGifRgbaEntry(gs, *(u32*)&color);
                // Right of the centre, then its mirror to the left.
                AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(x), PalScreenToGs::Y(y), 0, 0);
                AddGifXyzfEntry(gs, PalScreenToGs::X(x + scale * 2.0f), PalScreenToGs::Y(y + scale * 10.0f), 0, 0);
                y = centerY + scale * tickY;
                x = centerX - scale * tickX;
                AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(x), PalScreenToGs::Y(y), 0, 0);
                AddGifXyzfEntry(gs, PalScreenToGs::X(x - scale * 2.0f), PalScreenToGs::Y(y + scale * 10.0f), 0, 0);
                tickX += 8.0f;
            }

            tickX = -5.0f;
            tickY = 24.0f;
            for (n = 0; n < 32; n++) {
                f32 x, y;
                f32 wave = ColorWave::At(tickY, wavelength, self->colorPhase);
                x = centerX + scale * tickX;
                y = centerY + scale * tickY;
                BinocucomColor color = BinocucomColor::Blend(darkColor, brightColor, 0.5f - wave * 0.5f);
                AddGifRgbaEntry(gs, *(u32*)&color);
                // Below the centre, then its mirror above.
                AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(x), PalScreenToGs::Y(y), 0, 0);
                AddGifXyzfEntry(gs, PalScreenToGs::X(x + scale * 10.0f), PalScreenToGs::Y(y + scale * 2.0f), 0, 0);
                y = centerY - scale * tickY;
                x = centerX + scale * tickX;
                AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(x), PalScreenToGs::Y(y), 0, 0);
                AddGifXyzfEntry(gs, PalScreenToGs::X(x + scale * 10.0f), PalScreenToGs::Y(y - scale * 2.0f), 0, 0);
                tickY += 8.0f;
            }
        }
    }

    // The drawing rectangle back over PAL's whole field.
    BeginGifTag(gs, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(gs, GS_SCISSOR_1, GS_SCISSOR(0, 639, 0, 255));
}
