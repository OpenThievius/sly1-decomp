// SPDX-License-Identifier: CC0-1.0
// PAL: the element's fields lie 0x310 later (aim at 0x580, icon 0x594, fade 0x598) and the
// screen is 640 by 468.6 (scale 0.5463, centre 234.3 and 1920).
struct SpinningSprite_eu {
    u8 pad0[0x580];
    f32 aim[4];
    u8 pad1[0x594 - 0x590];
    s32 icon;
    f32 alphaScale;         // 0x598: AimReticle::alphaScale
};
// Draws the spinning sprite element (an icon): its alpha fades toward 1 while menus and fades are
// clear and toward 0 otherwise (snapping at once when the camera snaps), and when visible it draws
// the icon turned by the element's angle.
void DrawSpinningSpriteElement(SpinningSprite_eu* self)
{
    Rgba4 col;
    Mat3 m;
    Vec4 p;
    if (self->icon == 0) {
        return;
    }
    // Fade in and out with the menus
    f32 target = AreMenusAndFadeClear() != 0 ? 1.0f : 0.0f;
    if (g_camera->snapping != 0) {
        self->alphaScale = target;
    } else {
        self->alphaScale = ApproachValueWithRamp(self->alphaScale, target, g_frameStep, (RampProfile*)g_walkerAlphaRamp, 0);
    }
    if (self->alphaScale == 0.0f) {
        return;
    }
    // packet data: skips the GIF tag quadword, not an object field
    AppendPacketQuadwords(&g_gsPacketWriter, ((SpriteIcon*)self->icon)->packets->count - 1, ((SpriteIcon*)self->icon)->packets->data + 0x10);
    // The icon's quad, spun by the clock, at the reticle's point on screen
    BeginGifTag(&g_gsPacketWriter, 0, 1, 0xE);
    AddGifRegisterWrite(&g_gsPacketWriter, 0x47, 0x30000);
    *(u32*)&col = 0x80FFFFFF;
    BuildAxisAngleMatrix(&g_unitZVector, g_gameTime * g_walkerSpinRate, &m);
    BeginGifTag(&g_gsPacketWriter, 0x5C, 3, 0x412);
    col.a = (u8)(s32)(self->alphaScale * (f32)col.a);
    for (u32 i = 0; i < 4; i++) {
        f32 sx = self->aim[0] * 320.0f + 320.0f;
        f32 sy = self->aim[1] * -234.305084f + 234.305084f;
        Vu0::Q(p) = Vu0::Rotate(m, Vu0::Q(g_walkerQuadCorners[i * 4]));
        p.x = p.x + sx;
        p.y = p.y + sy;
        AddGifStEntry(&g_gsPacketWriter, g_walkerQuadTexCoords[i * 2], g_walkerQuadTexCoords[i * 2 + 1], 1.0f);
        AddGifRgbaEntry(&g_gsPacketWriter, *(u32*)&col);
        f32 left = 1728.0f;
        s32 px = (s32)((p.x + left) * 16.0f);
        s32 py = (s32)((p.y * 0.546296298f + 1920.0f) * 16.0f);
        AddGifXyzfEntry(&g_gsPacketWriter, px, py, 0, 0);
    }
}
