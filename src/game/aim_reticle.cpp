// SPDX-License-Identifier: CC0-1.0
// The aim reticle, 0x181ED0 to 0x182470 (its .rodata from 0x24B16C, its .data from 0x264198): the
// spinning sprite element g_spinningSpriteElement (AimReticle, include/screen_element.h) that the
// turret van (turret_van.cpp) and the jetpack (clockwerk_boss.cpp) aim with. SteerTurretVanReticle
// moves it by the stick toward the aim spots, and DrawSpinningSpriteElement, its element table's
// draw method, draws it. Its end is a choice by role (fire_slug.cpp's head gives its range,
// 0x1821B0 to 0x182470). Its start is a choice by role too: the turret van's last read of .data is
// ThrowPlayerFromTurretVan's and its last of .rodata SetTurretVanMode's (the FLT_MAX at 0x24B168),
// the reticle's first of both SteerTurretVanReticle's, and each section follows the code's order,
// so the cut could lie at 0x181BC8, 0x181D28, 0x181D88, 0x181DA8 or 0x181ED0. Its .data, of floats
// and arrays of them, sits on 8 and follows the van's at 0x264194 after 4 bytes of padding, which
// one file would leave as well. The name is ours, after its role.
#include "common.h"
#include "pad_record.h"
#include "cursor_animator.h"
#include "game_clock.h"
#include "vu0.h"
#include "screen_element.h"
#include "switched_collider.h"
#include "game_progress.h"
#include "gs_registers.h"
#include "globals.h"
#include "fpu.h"
#include "ramp_profile.h"
#include "transform_object.h"
#include "clamp_helper.h"
#include "functions/camera.h"
#include "functions/game_progress.h"
#include "functions/matrix.h"
#include "functions/packet_writer.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/oscillator.h"
#include "math_constants.h"
#include "screen_to_gs.h"

#define RETICLE_PRIM (GS_PRIM_TRIANGLE_STRIP | GS_PRIM_GOURAUD | GS_PRIM_TEXTURED | GS_PRIM_BLEND)
#define RETICLE_TEST GS_TEST(0, 0, 0, 0, 0, 0, 1, GS_ZTEST_ALWAYS)
#define RETICLE_OPAQUE_WHITE 0x80FFFFFF

extern f32 g_frameStep;

// The file's .data, 0x264198 to 0x264230: the reticle's tuning values, its texture coordinates
// and its corners.
f32 g_turretVanAimRateRamp[3] = { 20.0f, 0.0f, 0.100000001f };
f32 g_turretVanAimRateScale = 1.5f;
f32 g_turretVanAimDistanceRamp[4] = { 5000.0f, 500.0f, 0.150000006f, 0.0f };
f32 g_turretVanReticleAlphaRamp[3] = { 5.0f, 0.0f, 0.100000001f };
f32 g_turretVanReticleSpinRate = 3.0f;
f32 g_turretVanReticleTexCoords[10] = { 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
f32 g_turretVanReticleCorners[16] = { 24.0f, -24.0f, 0.0f, 0.0f, 24.0f, 24.0f, 0.0f, 0.0f, -24.0f, -24.0f, 0.0f, 0.0f, -24.0f, 24.0f, 0.0f, 0.0f };

// Steers the reticle (each frame the walker is aimed, ControlTurretVan): of the aim spots at least
// 100 in front of the camera it picks the one nearest the reticle on screen, less its apparent
// radius (the current target counting half; a tie goes to the nearer), then moves the reticle by the
// stick at eased rates and eases its depth toward the chosen spot's, at least 1000.
void SteerTurretVanReticle(AimReticle* self, PadRecord* pad)
{
    Vec4 screen;
    Vec4 best;
    f32 bestScore = F32_MAX;
    Vu0::Q(best) = Vu0::FromFloats(0.0f, 0.0f, 2000.0f);
    AimSpot* chosen = NULL;
    // The aim spot in front of the camera nearest the reticle (the current one counts half)
    for (AimSpot* spot = (AimSpot*)g_aimSpotList.list.head; spot != NULL; spot = *(AimSpot**)&spot->link) {
        GetObjectWorldPosition(spot, &screen);
        ProjectPointToCamera(g_camera, &screen, (f32*)&screen);
        if (screen.z < 100.0f) {
            continue;
        }
        f32 screenRadius = spot->radius / (screen.z * g_camera->projectionScaleX);
        u128 offset = Vu0::Sub(Vu0::Q(screen), Vu0::Q(self->aim));
        f32 minScore = 0.0001f;
        f32 score = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(offset, offset))) - screenRadius;
        score = minScore >? score;
        if (spot == self->target) {
            score *= 0.5f;
        }
        if (score < bestScore || (score == bestScore && screen.z < best.z)) {
            Vu0::Q(best) = Vu0::Q(screen);
            bestScore = score;
            chosen = spot;
        }
    }
    // The stick moves the reticle at eased rates (Y inverted by the option); its depth eases
    // to the chosen spot's, at least 1000
    self->rateX = ApproachValueWithRamp(self->rateX, pad->stickX, g_gameClock.dt, (RampProfile*)g_turretVanAimRateRamp, NULL);
    f32 stickY = pad->stickY;
    if (g_saveData->optionFlags & GAME_OPTION_INVERT_TURRET) {
        stickY = -stickY;
    }
    self->rateY = ApproachValueWithRamp(self->rateY, stickY, g_gameClock.dt, (RampProfile*)g_turretVanAimRateRamp, NULL);
    self->aim[0] = ClampHelper::Of(self->aim[0] + g_gameClock.dt * self->rateX * g_turretVanAimRateScale, -1.0f, 1.0f);
    self->aim[1] = ClampHelper::Of(self->aim[1] - g_gameClock.dt * self->rateY * g_turretVanAimRateScale, -1.0f, 1.0f);
    f32 minDepth = 1000.0f;
    self->aim[2] = ApproachValueWithRamp(self->aim[2], minDepth >? best.z, g_gameClock.dt, (RampProfile*)g_turretVanAimDistanceRamp, NULL);
    self->target = chosen;
}

// Draws the reticle (each frame): its alpha eases toward 1 while menus and fades are clear and
// toward 0 otherwise (at once when the camera snaps); while visible it sends the icon's texture
// set-up and then a 48-pixel quad spun by the clock at the reticle's point on screen.
void DrawSpinningSpriteElement(AimReticle* self)
{
    Rgba4 color;
    Mat3 spin;
    Vec4 corner;
    if (self->icon == NULL) {
        return;
    }
    // Fade in and out with the menus
    f32 targetAlpha = AreMenusAndFadeClear() != 0 ? 1.0f : 0.0f;
    if (g_camera->snapping != 0) {
        self->alphaScale = targetAlpha;
    } else {
        self->alphaScale = ApproachValueWithRamp(self->alphaScale, targetAlpha, g_frameStep, (RampProfile*)g_turretVanReticleAlphaRamp, NULL);
    }
    if (self->alphaScale == 0.0f) {
        return;
    }
    // The icon's packet after its GIF tag quadword
    AppendPacketQuadwords(&g_gsPacketWriter, self->icon->ents->type - 1, self->icon->ents->data + 1);
    // The icon's quad, spun by the clock, at the reticle's point on screen
    BeginGifTag(&g_gsPacketWriter, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&g_gsPacketWriter, GS_TEST_1, RETICLE_TEST);
    *(u32*)&color = RETICLE_OPAQUE_WHITE;
    BuildAxisAngleMatrix(&g_unitZVector, g_gameTime * g_turretVanReticleSpinRate, &spin);
    BeginGifTag(&g_gsPacketWriter, RETICLE_PRIM, 3, GIF_REGS3(GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_XYZF2));
    color.a = (u8)(s32)(self->alphaScale * (f32)color.a);
    for (u32 i = 0; i < 4; i++) {
        f32 centerX = self->aim[0] * SCREEN_CENTER_X + SCREEN_CENTER_X;
        f32 centerY = self->aim[1] * -SCREEN_CENTER_Y + SCREEN_CENTER_Y;
        Vu0::Q(corner) = Vu0::Rotate(spin, Vu0::Q(g_turretVanReticleCorners[i * 4]));
        corner.x = corner.x + centerX;
        corner.y = corner.y + centerY;
        AddGifStEntry(&g_gsPacketWriter, g_turretVanReticleTexCoords[i * 2], g_turretVanReticleTexCoords[i * 2 + 1], 1.0f);
        AddGifRgbaEntry(&g_gsPacketWriter, *(u32*)&color);
        f32 left = GS_FIELD_LEFT;
        s32 gsX = (s32)((corner.x + left) * GS_SUBPIXELS);
        s32 gsY = (s32)((corner.y * GS_LINES_PER_UNIT + GS_FIELD_TOP) * GS_SUBPIXELS);
        AddGifXyzfEntry(&g_gsPacketWriter, gsX, gsY, 0, 0);
    }
}
