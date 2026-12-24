// SPDX-License-Identifier: CC0-1.0
// The aim reticle (g_aimReticle): the spinning sprite that the turret van (turret_van.cpp) and Sly's
// jetpack (clockwerk_boss.cpp) aim with. This file steers it for the turret van; the jetpack's own
// code does so for the jetpack.
#include "common.h"
#include "pad_record.h"
#include "material.h"
#include "game_clock.h"
#include "vu0.h"
#include "aim_reticle.h"
#include "game_progress.h"
#include "gs_registers.h"
#include "camera.h"
#include "ramp_profile.h"
#include "aim_spot.h"
#include "scalar_math.h"
#include "functions/camera.h"
#include "functions/game_progress.h"
#include "functions/gif_writer.h"
#include "functions/matrix.h"
#include "functions/packet_writer.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/transform_object.h"
#include "functions/aim_spot.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/render_frame.h"
#include "math_constants.h"
#include "screen_to_gs.h"

#define RETICLE_PRIM (GS_PRIM_TRIANGLE_STRIP | GS_PRIM_GOURAUD | GS_PRIM_TEXTURED | GS_PRIM_BLEND)
#define RETICLE_OPAQUE_WHITE 0x80FFFFFF

#define RETICLE_DEPTH_WITHOUT_TARGET 2000.0f
#define RETICLE_MIN_DEPTH 1000.0f
#define RETICLE_MIN_TARGET_DEPTH 100.0f     // no aim spot nearer the camera is a target
#define RETICLE_TARGET_HOLD_FACTOR 0.5f     // the current target's distance is multiplied by this, so that it is kept

RampProfileHead g_turretVanAimRateRamp = { 20.0f, 0.0f, 0.1f };
f32 g_turretVanAimRateScale = 1.5f;
RampProfile g_turretVanAimDistanceRamp = { 5000.0f, 500.0f, 0.15f, 0.0f };
RampProfileHead g_aimReticleAlphaRamp = { 5.0f, 0.0f, 0.1f };
f32 g_aimReticleSpinRate = 3.0f;
// The sprite's four corners as a triangle strip: their texture coordinates, two each (the fifth pair is unused), and
// their places about its center.
f32 g_aimReticleTexCoords[] = { 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
Vec4U g_aimReticleCorners[] = {
    { 24.0f, -24.0f, 0.0f, 0.0f },
    { 24.0f, 24.0f, 0.0f, 0.0f },
    { -24.0f, -24.0f, 0.0f, 0.0f },
    { -24.0f, 24.0f, 0.0f, 0.0f },
};

// Steers the reticle by the stick and picks its target: the aim spot in front of the camera whose
// edge is nearest the reticle on screen. The current target's distance counts half, so that it is
// not lost too easily; a tie goes to the spot nearer the camera. The reticle's depth eases to the
// target's.
void SteerTurretVanReticle(AimReticle* self, PadRecord* pad)
{
    Vec4 screen;
    Vec4 best;
    f32 bestScore = F32_MAX;
    Vu0::Q(best) = Vu0::FromFloats(0.0f, 0.0f, RETICLE_DEPTH_WITHOUT_TARGET);
    AimSpot* chosen = NULL;
    for (AimSpot* spot = (AimSpot*)g_aimSpotList.list.head; spot; spot = (AimSpot*)spot->link.next) {
        GetObjectWorldPosition(spot, &screen);
        ProjectPointToCamera(g_camera, &screen, &screen);
        if (screen.z < RETICLE_MIN_TARGET_DEPTH) {
            continue;
        }
        f32 screenRadius = spot->radius / (screen.z * g_camera->projectionScaleX);
        f32 score = Vu0::DistanceXY(screen, self->aim) - screenRadius;
        score = MaxF(0.0001f, score);
        if (spot == self->target) {
            score *= RETICLE_TARGET_HOLD_FACTOR;
        }
        if (score < bestScore || (score == bestScore && screen.z < best.z)) {
            best = screen;
            bestScore = score;
            chosen = spot;
        }
    }
    self->aimRate.x = ApproachValueWithRamp(self->aimRate.x, pad->leftStick.x, g_gameClock.dt,
                                            &g_turretVanAimRateRamp, NULL);
    f32 stickY = pad->leftStick.y;
    if (g_saveData->flags & GAME_FLAG_INVERT_TURRET) {
        stickY = -stickY;
    }
    self->aimRate.y = ApproachValueWithRamp(self->aimRate.y, stickY, g_gameClock.dt,
                                            &g_turretVanAimRateRamp, NULL);
    self->aim.x = ClampBetween(self->aim.x + g_gameClock.dt * self->aimRate.x * g_turretVanAimRateScale,
                               -1.0f, 1.0f);
    self->aim.y = ClampBetween(self->aim.y - g_gameClock.dt * self->aimRate.y * g_turretVanAimRateScale,
                               -1.0f, 1.0f);
    self->aim.z = ApproachValueWithRamp(self->aim.z, MaxF(RETICLE_MIN_DEPTH, best.z), g_gameClock.dt,
                                        &g_turretVanAimDistanceRamp.ramp, NULL);
    self->target = chosen;
}

// Draws the reticle: its icon on a square 48 pixels wide that spins at the reticle's place on screen. It
// fades out under menus and screen fades, at once when the camera snaps.
void DrawAimReticle(AimReticle* self)
{
    if (!self->icon) {
        return;
    }
    f32 targetAlpha = AreMenusAndFadeClear() ? 1.0f : 0.0f;
    if (g_camera->snapping) {
        self->alphaScale = targetAlpha;
    } else {
        self->alphaScale = ApproachValueWithRamp(self->alphaScale, targetAlpha, g_gameClock.step,
                                                 &g_aimReticleAlphaRamp, NULL);
    }
    if (self->alphaScale == 0.0f) {
        return;
    }
    // The icon's registers: its packet without the first GIF tag, which is reserved for a model's vertices.
    AppendPacketQuadwords(&g_gsPacketWriter, self->icon->passes->frameQuadwords - 1,
                          self->icon->passes->frames + 1);
    BeginGifTag(&g_gsPacketWriter, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&g_gsPacketWriter, GS_TEST_1, GS_TEST_DRAW_ALL);
    Rgba color;
    color.word = RETICLE_OPAQUE_WHITE;
    Mat3 spin;
    BuildAxisAngleMatrix(&g_unitZVector, g_gameClock.time * g_aimReticleSpinRate, &spin);
    BeginGifTag(&g_gsPacketWriter, RETICLE_PRIM, 3, GIF_REGS3(GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_XYZF2));
    color.a = (s32)(self->alphaScale * color.a);
    for (u32 i = 0; i < ARRAY_COUNT(g_aimReticleCorners); i++) {
        Vec4 corner;
        Vu0::Q(corner) = Vu0::Rotate(spin, Vu0::Q(g_aimReticleCorners[i]));
        corner.x += ProjectionToScreenX(self->aim.x);
        corner.y += ProjectionToScreenY(self->aim.y);
        AddGifStEntry(&g_gsPacketWriter, g_aimReticleTexCoords[i * 2], g_aimReticleTexCoords[i * 2 + 1], 1.0f);
        AddGifRgbaEntry(&g_gsPacketWriter, color.word);
        AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(corner.x), ScreenToGs::Y(corner.y), 0, 0);
    }
}
