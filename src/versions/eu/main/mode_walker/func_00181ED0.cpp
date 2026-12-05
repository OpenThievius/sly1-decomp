// SPDX-License-Identifier: CC0-1.0
// PAL: the aim's fields at 0x570 to 0x590 (US 0x260 to 0x280; PAL's ScreenElement is 0x310
// bytes longer).

// g_spinningSpriteElement as PAL lays it out, for the aim's fields.
struct PalAimReticle {
    u8 pad000[0x570];
    f32 rateX;                  // 0x570
    f32 rateY;                  // 0x574
    u8 pad578[0x580 - 0x578];
    f32 aim[4];                 // 0x580
    void* target;               // 0x590
};

// Steers the reticle (each frame the walker is aimed, ControlModeWalker): of the aim spots at least
// 100 in front of the camera it picks the one nearest the reticle on screen, less its apparent
// radius (the current target counting half; a tie goes to the nearer), then moves the reticle by the
// stick at eased rates and eases its depth toward the chosen spot's, at least 1000.
void SteerWalkerAimAtNearestTarget(AimReticle* element, PadStick* pad)
{
    PalAimReticle* self = (PalAimReticle*)element;
    Vec4 screen;
    Vec4 best;
    f32 bestScore = MODE_WALKER_FLOAT_MAX;
    Vu0::Q(best) = Vu0::FromFloats(0.0f, 0.0f, 2000.0f);
    AimSpot* chosen = 0;
    // The aim spot in front of the camera nearest the reticle (the current one counts half)
    for (AimSpot* spot = (AimSpot*)g_aimSpotList.list.head; spot != 0; spot = *(AimSpot**)&spot->link) {
        GetObjectWorldPosition(spot, &screen);
        ProjectPointToCamera(g_camera, &screen, (f32*)&screen);
        if (screen.z < 100.0f) {
            continue;
        }
        f32 screenRadius = spot->radius / (screen.z * *(f32*)((u8*)g_camera + 0x1F0));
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
    self->rateX = ApproachValueWithRamp(self->rateX, pad->x, g_gameClock.dt, (RampProfile*)g_walkerAimRateRamp, 0);
    f32 stickY = pad->y;
    if (g_saveData->optionFlags & GAME_OPTION_INVERT_TURRET) {
        stickY = -stickY;
    }
    self->rateY = ApproachValueWithRamp(self->rateY, stickY, g_gameClock.dt, (RampProfile*)g_walkerAimRateRamp, 0);
    self->aim[0] = ClampHelper::Of(self->aim[0] + g_gameClock.dt * self->rateX * g_walkerAimRateScale, -1.0f, 1.0f);
    self->aim[1] = ClampHelper::Of(self->aim[1] - g_gameClock.dt * self->rateY * g_walkerAimRateScale, -1.0f, 1.0f);
    f32 minDepth = 1000.0f;
    self->aim[2] = ApproachValueWithRamp(self->aim[2], minDepth >? best.z, g_gameClock.dt, (RampProfile*)g_walkerAimDistanceRamp, 0);
    self->target = chosen;
}
