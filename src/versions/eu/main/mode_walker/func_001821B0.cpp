// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the element's fields lie 0x310 later (aim at 0x580, icon 0x594, fade 0x598) and the
// screen is 640 by 468.6 (scale 0.5463, centre 234.3 and 1920).
struct SpinningSprite_eu {
    u8 pad0[0x580];
    f32 aim[4];
    u8 pad1[0x594 - 0x590];
    s32 icon;
    f32 alphaScale;         // 0x598: AimReticle::alphaScale
};

// Draws the reticle (each frame): its alpha eases toward 1 while menus and fades are clear and
// toward 0 otherwise (at once when the camera snaps); while visible it sends the icon's texture
// set-up and then a 48-pixel quad spun by the clock at the reticle's point on screen.
void DrawSpinningSpriteElement(SpinningSprite_eu* self)
{
    Rgba4 color;
    Mat3 spin;
    Vec4 corner;
    if (self->icon == 0) {
        return;
    }
    // Fade in and out with the menus
    f32 targetAlpha = AreMenusAndFadeClear() != 0 ? 1.0f : 0.0f;
    if (g_camera->snapping != 0) {
        self->alphaScale = targetAlpha;
    } else {
        self->alphaScale = ApproachValueWithRamp(self->alphaScale, targetAlpha, g_frameStep, (RampProfile*)g_walkerAlphaRamp, 0);
    }
    if (self->alphaScale == 0.0f) {
        return;
    }
    // The icon's packet after its GIF tag quadword
    AppendPacketQuadwords(&g_gsPacketWriter, ((SpriteIcon*)self->icon)->packets->count - 1, ((SpriteIcon*)self->icon)->packets->data + 0x10);
    // The icon's quad, spun by the clock, at the reticle's point on screen
    BeginGifTag(&g_gsPacketWriter, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&g_gsPacketWriter, GS_TEST_1, RETICLE_TEST);
    *(u32*)&color = RETICLE_OPAQUE_WHITE;
    BuildAxisAngleMatrix(&g_unitZVector, g_gameTime * g_walkerSpinRate, &spin);
    BeginGifTag(&g_gsPacketWriter, RETICLE_PRIM, 3, GIF_REGS3(GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_XYZF2));
    color.a = (u8)(s32)(self->alphaScale * (f32)color.a);
    for (u32 i = 0; i < 4; i++) {
        f32 centerX = self->aim[0] * SCREEN_CENTER_X + SCREEN_CENTER_X;
        f32 centerY = self->aim[1] * -PAL_SCREEN_CENTER_Y + PAL_SCREEN_CENTER_Y;
        Vu0::Q(corner) = Vu0::Rotate(spin, Vu0::Q(g_walkerQuadCorners[i * 4]));
        corner.x = corner.x + centerX;
        corner.y = corner.y + centerY;
        AddGifStEntry(&g_gsPacketWriter, g_walkerQuadTexCoords[i * 2], g_walkerQuadTexCoords[i * 2 + 1], 1.0f);
        AddGifRgbaEntry(&g_gsPacketWriter, *(u32*)&color);
        // The left edge in a variable of its own (written inline the code differs)
        f32 left = GS_FIELD_LEFT;
        s32 gsX = (s32)((corner.x + left) * GS_SUBPIXELS);
        s32 gsY = (s32)((corner.y * PAL_GS_LINES_PER_UNIT + PAL_GS_FIELD_TOP) * GS_SUBPIXELS);
        AddGifXyzfEntry(&g_gsPacketWriter, gsX, gsY, 0, 0);
    }
}
