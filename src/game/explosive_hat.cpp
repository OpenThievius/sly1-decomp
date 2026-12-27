// SPDX-License-Identifier: CC0-1.0
// The explosive hat of Sly's Mine move (ExplosiveHat).
#include "common.h"
#include "game_clock.h"
#include "explosive.h"
#include "object_message.h"
#include "player.h"
#include "scalar_math.h"
#include "scaled_quadword.h"
#include "functions/base_object.h"
#include "functions/explosive.h"
#include "functions/collider.h"
#include "functions/matrix.h"
#include "functions/explosive_hat.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/math_helpers.h"
#include "functions/memory_set.h"
#include "functions/player.h"

f32 g_explosiveHatSpinRate = 10.0f;
f32 g_explosiveHatPushSpeed = 50.0f;
f32 g_explosiveHatUprightGain[] = { 0.0f, 45.0f, 0.0f, 0.0f };
f32 g_explosiveHatSpinGain[] = { 0.0f, 2.5f, 0.0f, 0.0f };
f32 g_explosiveHatPushGain[] = { 0.0f, 7.5f, 0.0f, 0.0f };
// The share of those gains it has, by the time since it was dropped.
QuadraticCurve g_explosiveHatGainCurve = { { 0.0f, 4.0f, 0.0f } };

// Returns what the explosive hat appears at: Sly's hat, worn, held or tossed, or the bone of his head when he has none.
static inline BaseObject* FindHatPlace(Player* self)
{
    BaseObject* place;
    u32 i;
    for (i = 0; i < PLAYER_HAT_COUNT; i++) {
        place = self->hatParts[i];
        if (place && IsObjectAttached(place)) {
            break;
        }
    }
    if (i >= PLAYER_HAT_COUNT) {
        place = self->headBone;
    }
    return place;
}

// Sly drops the hat he wears, and the explosive one takes its place.
void DropPlayerExplosiveHat(Player* self)
{
    ExplosiveHat* hat = self->mine;
    if (!hat) {
        return;
    }
    BaseObject* place = FindHatPlace(self);
    hat->desc->addToParent(hat);
    hat->descriptor()->reparent(hat, NULL);
    hat->descriptor()->copyFrameFrom(hat, (PlacedObject*)place);
    hat->startTime = g_gameClock.time;
    hat->spinning = 1;
    if (place != self->headBone) {
        place->desc->removeFromParent(place);
    }
}

s32 TestExplosiveHatIgnoresContact(ExplosiveHat* self, Collider* other)
{
    if (other == g_player) {
        return 1;
    }
    return TestCollidersIgnoreContact(self, other);
}

// Until the hat touches something it is held upright, spins and drifts forward. What steers it grows to its full
// strength over the first quarter of a second.
void StepExplosiveHat(ExplosiveHat* self, f32 dt)
{
    Mat3 upright;
    Vec4 push;
    Vec4 spin;
    SpringGains uprightGains;
    SpringGains rateGains;
    StepCollider(self, dt);
    f32 gainShare = g_unitRange.Limit(g_explosiveHatGainCurve.Eval(g_gameClock.time - self->startTime));
    RotateMatrixUpright(&self->rot, NULL, &upright);
    StoreScaledQuadword(&uprightGains, gainShare, g_explosiveHatUprightGain);
    StoreScaledQuadword(&rateGains, gainShare, g_explosiveHatSpinGain);
    if (self->spinning != 0) {
        Vu0::Q(spin) = Vu0::MulX(Vu0::Q(self->rot.r[2]), Vu0::LoadScalar(g_explosiveHatSpinRate));
    } else {
        spin = g_zeroVector;
        Vu0::Q(uprightGains) = Vu0::Q(g_zeroCurve); // all zero: it is no longer held upright
    }
    SteerColliderTowardRotation(self, &upright, uprightGains.gains, &spin, rateGains.gains, dt);
    if (self->spinning != 0) {
        Vu0::Q(push) = Vu0::MulX(Vu0::Q(self->rot.r[0]), Vu0::LoadScalar(g_explosiveHatPushSpeed));
    } else {
        push = g_zeroVector;
    }
    StoreScaledQuadword(&rateGains, gainShare, g_explosiveHatPushGain);
    SteerColliderTowardPosition(self, NULL, NULL, &push, rateGains.gains, dt);
}

void HandleExplosiveHatContact(ExplosiveHat* self, BodyContact* contact, s32 end)
{
    HandleExplosiveContact(self, contact, end);
    self->spinning = 0;
}

void HandleExplosiveHatNotification(ExplosiveHat* self, s32 kind, ObjectNotice* notice)
{
    HandleExplosiveNotification(self, kind, notice);
    if (kind == OBJECT_NOTIFY_CONTACT_BEGAN && notice->object == self) {
        self->spinning = 0;
    }
}

void InitHitRequest(HitRequest* self, s32 kind, PlacedObject* source)
{
    FillMemory(self, 0, sizeof(*self));
    self->source = source;
    self->kind = kind;
    self->context = source;
}
