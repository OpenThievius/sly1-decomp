// SPDX-License-Identifier: CC0-1.0
// The cone guard, a guard without a flashlight: it sees all around up close and in a narrowing cone further
// out, but only what is on its leash.
#include "common.h"
#include "class_id.h"
#include "vu0.h"
#include "object_finder.h"
#include "functions/agent.h"
#include "functions/signal_repeater.h"
#include "functions/heap.h"
#include "functions/patrol_stop.h"
#include "functions/world_builtins.h"
#include "functions/object_finder.h"
#include "functions/animation.h"
#include "functions/object_class.h"

#include "gathered_objects.h"
#include "patrol_stop.h"
#include "agent_state.h"
#include "cone_guard.h"
#include "math_constants.h"
#include "libm.h"

// The sight and leash of a cone guard whose level does not give it others.
#define CONE_GUARD_NEAR_RANGE 1000.0f
#define CONE_GUARD_FAR_RANGE 1500.0f
#define CONE_GUARD_NEAR_ANGLE PI                        // to either side: all around
#define CONE_GUARD_FAR_ANGLE DEGREES_TO_RADIANS(45.0f)
#define CONE_GUARD_LEASH_DISTANCE 2000.0f
#define CONE_GUARD_LEASH_HEIGHT 300.0f
#define CONE_GUARD_ATTACK_RANGE_MAX 300.0f
#define CONE_GUARD_ATTACK_ANGLE_LIMIT DEGREES_TO_RADIANS(60.0f)

void InitConeGuard(ConeGuard* self)
{
    InitAgent(self);
    self->nearRange = CONE_GUARD_NEAR_RANGE;
    self->farRange = CONE_GUARD_FAR_RANGE;
    self->farAngle = CONE_GUARD_FAR_ANGLE;
    self->nearAngle = CONE_GUARD_NEAR_ANGLE;
    self->sightZoneId = OBJECT_ID_NONE;
    self->leashDistance = CONE_GUARD_LEASH_DISTANCE;
    self->leashHeight = CONE_GUARD_LEASH_HEIGHT;
    self->leashZoneId = OBJECT_ID_NONE;
    self->attackRange.Set(0.0f, CONE_GUARD_ATTACK_RANGE_MAX);
    self->attackAngleLimit = CONE_GUARD_ATTACK_ANGLE_LIMIT;
}

// Finds its zones and gives each stop of its patrol that has no group one of its own, which ends a stop without an
// animation when its time is up (UpdatePatrolStopGroup).
// Bug: such a group has no squad, so it never starts a guard that waits at a stop with a groupId: the guard stays there
// until something else, such as an alert or a hit, takes it away.
void StartConeGuard(ConeGuard* self)
{
    GatheredPatrolStops gathered;

    StartAgent(self);
    if (self->leashZoneId != OBJECT_ID_NONE) {
        self->leashZone = (ZoneShape*)FindNearestObjectById(self->world, self->leashZoneId, self);
    }
    if (self->sightZoneId != OBJECT_ID_NONE) {
        self->sightZone = (ZoneShape*)FindNearestObjectById(self->world, self->sightZoneId, self);
    }
    if (self->patrolClip) {
        PushBackMemoryMark();
        GatherAnimationEventObjects(self->patrolClip, self, &gathered.count, (BaseObject***)&gathered.stops);
        for (s32 i = 0; i < gathered.count; i++) {
            PatrolStop* stop = gathered.stops[i];
            if (!stop->group) {
                stop->group = CreatePatrolStopGroup();
                AddPatrolStopToGroup(stop->group, stop);
            }
        }
        PopBackMemoryMark();
    }
}

void DrawConeGuard(ConeGuard* self, Camera* camera, FadedTransform* transform)
{
    DrawAgent(self, camera, transform);
}

// Whether the guard must give its target up: it sees nothing, or the target is missing, going down or off the leash.
static inline s32 HasConeGuardLostTarget(ConeGuard* self, PlacedObject* target)
{
    if (self->disabled || !target) {
        return 1;
    }
    if (IsObjectOfKind(target, CLASS_CONTROLLABLE)
        && ((Controllable*)target)->descriptor()->getHitPhase((Controllable*)target) == HIT_PHASE_DOWN) {
        return 1;
    }
    if (self->leashZone) {
        return !IsPointInsideZoneShape(self->leashZone, &target->worldPos);
    }
    if (fabsf(target->worldPos.z - self->initialPos.z) > self->leashHeight) {
        return 1;
    }
    return self->leashDistance < Vu0::DistanceXY(target->worldPos, self->initialPos);
}

// Whether the guard sees its target. It never sees one beyond its leash or going down. Until it has seen the
// target, that has to be in the sight zone or the cone, and not hidden; from then on it keeps seeing it.
s32 CanConeGuardSeeTarget(ConeGuard* self)
{
    if (IsPadSelectFlagHeld(self->world) || self->state == AGENT_STATE_HURT || self->state == AGENT_STATE_DEFEATED) {
        return 0;
    }
    PlacedObject* target = self->descriptor()->selectTarget(self);
    if (HasConeGuardLostTarget(self, target)) {
        self->engaged = 0;
        return 0;
    }
    if (self->engaged || self->launched) {
        return 1;
    }
    if (!self->sightZone || !IsPointInsideZoneShape(self->sightZone, &target->worldPos)) {
        f32 distance = Vu0::DistanceXY(self->worldPos, target->worldPos);
        if (!(distance < self->farRange)) {
            return 0;
        }
        f32 angle;
        if (distance < self->nearRange) {
            angle = self->nearAngle;
        } else {
            f32 t = (distance - self->nearRange) / (self->farRange - self->nearRange);
            angle = t * self->farAngle + (1.0f - t) * self->nearAngle;
        }
        if (!(fabsf(ComputeAgentTargetBearing(self)) <= angle)) {
            return 0;
        }
    }
    if (IsPlayerHiddenFromAgent(self)) {
        return 0;
    }
    self->engaged = 1;
    return 1;
}
