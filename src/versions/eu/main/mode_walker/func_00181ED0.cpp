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

// Moves the element's aim point toward the nearest candidate: each object of the class 75 list that
// is in front of the camera (depth at least 100) is projected to the screen, scored by its distance
// from the current aim point scaled by its apparent size, and the best one is chosen; the pad stick
// input is then applied around it.
void SteerWalkerAimAtNearestTarget(AimReticle* element, PadStick* pad)
{
    PalAimReticle* self = (PalAimReticle*)element;
    Vec4 p;
    Vec4 best;
    f32 bestScore = 3.40282347e+38f;
    Vu0::Q(best) = Vu0::FromFloats(0.0f, 0.0f, 2000.0f);
    AimSpot* chosen = 0;
    // The aim spot in front of the camera nearest the reticle (the current one counts half)
    for (AimSpot* o = (AimSpot*)g_aimSpotList.list.head; o != 0; o = *(AimSpot**)&o->link) {
        GetObjectWorldPosition(o, &p);
        ProjectPointToCamera(g_camera, &p, (f32*)&p);
        if (p.z < 100.0f) {
            continue;
        }
        f32 r = o->radius / (p.z * *(f32*)((u8*)g_camera + 0x1F0));
        u128 d = Vu0::Sub(Vu0::Q(p), Vu0::Q(self->aim));
        f32 eps = 0.0001f;
        f32 score = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(d, d))) - r;
        score = eps >? score;
        if (o == self->target) {
            score *= 0.5f;
        }
        if (score < bestScore || (score == bestScore && p.z < best.z)) {
            Vu0::Q(best) = Vu0::Q(p);
            bestScore = score;
            chosen = o;
        }
    }
    // The stick moves the reticle at eased rates (Y inverted by the option); its depth eases
    // to the chosen spot's, at least 1000
    self->rateX = ApproachValueWithRamp(self->rateX, pad->x, g_gameClock.dt, (RampProfile*)g_walkerAimRateRamp, 0);
    f32 y = pad->y;
    if (g_saveData->optionFlags & 0x400) {
        y = -y;
    }
    self->rateY = ApproachValueWithRamp(self->rateY, y, g_gameClock.dt, (RampProfile*)g_walkerAimRateRamp, 0);
    self->aim[0] = ClampHelper::Of(self->aim[0] + g_gameClock.dt * self->rateX * g_walkerAimRateScale, -1.0f, 1.0f);
    self->aim[1] = ClampHelper::Of(self->aim[1] - g_gameClock.dt * self->rateY * g_walkerAimRateScale, -1.0f, 1.0f);
    f32 far = 1000.0f;
    self->aim[2] = ApproachValueWithRamp(self->aim[2], far >? best.z, g_gameClock.dt, (RampProfile*)g_walkerAimDistanceRamp, 0);
    self->target = chosen;
}
