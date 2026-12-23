// SPDX-License-Identifier: CC0-1.0
// The explosive hat of Sly's Mine move (ExplosiveHat).
#include "common.h"
#include "game_clock.h"
#include "explosive.h"
#include "object_message.h"
#include "controllable.h"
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
f32 g_explosiveHatGainCurve[] = { 0.0f, 4.0f, 0.0f, 0.0f };

// Sly drops the hat he wears, and the explosive one takes its place.
void DropPlayerExplosiveHat(Player* self)
{
    ExplosiveHat* hat = self->mine;
    if (hat) {
        BaseObject* target = NULL;
        u32 i = 0;
        while (i < PLAYER_HAT_COUNT) {
            target = self->hatParts[i];
            if (target && IsObjectAttached(target)) {
                break;
            }
            i++;
        }
        if (i >= PLAYER_HAT_COUNT) {
            target = self->headBone;
        }
        hat->desc->addToParent(hat);
        hat->descriptor()->reparent(hat, NULL);
        hat->descriptor()->copyFrameFrom(hat, (PlacedObject*)target);
        hat->startTime = g_gameClock.time;
        hat->spinning = 1;
        if (target != self->headBone) {
            target->desc->removeFromParent(target);
        }
    }
}

s32 TestExplosiveHatIgnoresContact(ExplosiveHat* self, Collider* other)
{
    if (other == g_player) {
        return 1;
    }
    return TestCollidersIgnoreContact(self, other);
}

// The hat stands up over its first quarter of a second; until it touches something it spins and drifts
// forward.
void StepExplosiveHat(ExplosiveHat* self, f32 dt)
{
    Mat3 upright;
    Vec4 push;
    Vec4 spin;
    Vec4 uprightGains;
    SpringGains gains;
    StepCollider(self, dt);
    f32 gainShare = g_unitRange.Limit(EvaluateQuadratic(g_explosiveHatGainCurve, g_gameClock.time - self->startTime));
    RotateMatrixUpright(&self->rot, NULL, &upright);
    StoreScaledQuadword(&uprightGains, gainShare, g_explosiveHatUprightGain);
    StoreScaledQuadword(&gains, gainShare, g_explosiveHatSpinGain);
    if (self->spinning != 0) {
        Vu0::Q(spin) = Vu0::MulX(Vu0::Q(self->rot.r[2]), Vu0::LoadScalar(g_explosiveHatSpinRate));
    } else {
        spin = g_zeroVector;
        uprightGains = g_zeroCurve;
    }
    SteerColliderTowardRotation(self, &upright, &uprightGains.x, &spin, gains.gains, dt);
    if (self->spinning != 0) {
        Vu0::Q(push) = Vu0::MulX(Vu0::Q(self->rot.r[0]), Vu0::LoadScalar(g_explosiveHatPushSpeed));
    } else {
        push = g_zeroVector;
    }
    StoreScaledQuadword(&gains, gainShare, g_explosiveHatPushGain);
    SteerColliderTowardPosition(self, NULL, NULL, &push, gains.gains, dt);
}

void StopExplosiveHat(ExplosiveHat* self, BodyContact* contact, s32 end)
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

void InitHitRequest(HitRequest* self, s32 kind, void* source)
{
    FillMemory(self, 0, sizeof(*self));
    self->source = (PlacedObject*)source;
    self->kind = kind;
    self->context = source;
}
