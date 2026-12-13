// SPDX-License-Identifier: CC0-1.0
// The cone guard (class 0x0A), 0x167D68 to 0x168130 (no .rodata, .data or .bss of its own): its
// set-up, start, draw and sight test. Its start is placed_object_model.cpp's proved end (that
// file's static initializer); its end is not proved by retail, only by the change of role to
// the display (display.cpp): these four methods read no .rodata or .data, so the cut could lie
// from 0x167F10 to 0x168130. The name is ours, after its role.
#include "common.h"
#include "class_id.h"
#include "asm_func.h"
#include "system.h"
#include "listed_collision_part.h"
#include "pooled_object.h"
#include "path_curve_object.h"
#include "point_object.h"
#include "list_iter.h"
#include "attachment.h"
#include "globals.h"
#include "strip_mesh.h"
#include "bump_allocator.h"
#include "texture_header.h"
#include "shapes.h"
#include "vu0.h"
#include "object_finder.h"
#include "functions/agent.h"
#include "functions/cone_guard.h"
#include "functions/signal_repeater.h"
#include "functions/heap.h"
#include "functions/patrol_stop.h"
#include "functions/world.h"
#include "functions/placed_object.h"

#include "gathered_event_object.h"
#include "patrol_stop.h"
#include "agent_state.h"
#include "switched_collider.h"
#include "math_constants.h"

#define CONE_GUARD_HIT_PHASE_DYING 2            // getHitPhase: going down

// The sight cone and leash a cone guard starts with (level data may change them).
#define CONE_GUARD_NEAR_RANGE 1000.0f
#define CONE_GUARD_FAR_RANGE 1500.0f
#define CONE_GUARD_FAR_ANGLE 0.78539816f        // 45 degrees either way at farRange
#define CONE_GUARD_NEAR_ANGLE PI       // 180 degrees: all around up close
#define CONE_GUARD_LEASH_DISTANCE 2000.0f
#define CONE_GUARD_LEASH_HEIGHT 300.0f
#define CONE_GUARD_ATTACK_RANGE_MAX 300.0f
#define CONE_GUARD_ATTACK_ANGLE_LIMIT 1.04719755f   // 60 degrees

// The cone guard's init method: initializes the agent with its sight cone (ranges 1000 and 1500,
// angles 180 and 45 degrees), a leash of 2000 by 300, an attack range up to 300 within 60 degrees,
// and both zone ids unset.
void InitConeGuard(ConeGuard* self)
{
    InitAgent(self);
    self->nearRange = CONE_GUARD_NEAR_RANGE;
    self->farRange = CONE_GUARD_FAR_RANGE;
    self->farAngle = CONE_GUARD_FAR_ANGLE;
    self->nearAngle = CONE_GUARD_NEAR_ANGLE;
    self->leashDistance = CONE_GUARD_LEASH_DISTANCE;
    self->sightZoneId = -1;
    self->leashHeight = CONE_GUARD_LEASH_HEIGHT;
    self->zoneId = -1;
    self->attackRange.hi = CONE_GUARD_ATTACK_RANGE_MAX;
    self->attackRange.lo = 0;
    self->attackAngleLimit = CONE_GUARD_ATTACK_ANGLE_LIMIT;
}

// The cone guard's start method: starts the agent, then resolves its zone and sight zone objects by
// id (where the ids are set) and, if it has a patrol clip, gives each patrol stop the clip names
// (GatherAnimationEventObjects) a patrol stop group of its own with no owning squad (once), ahead
// of the squad's grouping (GroupGuardSquadPatrolStops), which makes no group for them (though a
// later member's stop with the same groupId still joins an earlier member's group). A grouped stop
// in a group no squad owns stays READY (UpdatePatrolStopGroup turns on only an owned group).
void StartConeGuard(ConeGuard* self)
{
    GatheredObjects gathered;
    s32 i;

    StartAgent(self);
    if (self->zoneId != -1) {
        self->zone = (PlacedObject*)FindNearestObjectById(self->world, self->zoneId, self);
    }
    if (self->sightZoneId != -1) {
        self->sightZone = (PlacedObject*)FindNearestObjectById(self->world, self->sightZoneId, self);
    }
    if (self->patrolClip != NULL) {
        PushBackMemoryMark();
        GatherAnimationEventObjects(self->patrolClip, self, &gathered.count, (BaseObject***)&gathered.items);
        for (i = 0; i < gathered.count; i++) {
            PatrolStop* stop = gathered.items[i];
            if (stop->group == NULL) {
                PatrolStopGroup* group = CreatePatrolStopGroup();
                stop->group = group;
                AddPatrolStopToGroup(group, stop);
            }
        }
        PopBackMemoryMark();
    }
}

// The cone guard's draw method (class 0x0A): draws it as any agent.
void DrawConeGuard(ConeGuard* self, void* camera, ScaledTransform* matrix)
{
    DrawAgent(self, camera, matrix);
}

// The cone guard's sight test (AgentDescriptor slot at 0x16C): whether it sees its target (1) or
// not (0). Never while the scene hold is set (IsPadSelectFlagHeld), while hurt or defeated, or
// when the target is off the leash (outside the zone, too far above or below, or too far from
// home), which also drops the engagement. Once engaged (or launched by an object pool) it keeps
// seeing; otherwise the target must be in the sight zone or the cone, and not hidden. Nothing in
// the way is tested. With the set-up values the cone is all around within 1000 (horizontally) and
// narrows linearly to 45 degrees either side at 1500: at 1250 it is 112.5 degrees either side.
s32 CanConeGuardSeeTarget(ConeGuard* self)
{
    if (IsPadSelectFlagHeld(self->world) != 0) {
        return 0;
    }
    if (self->state == AGENT_STATE_HURT) {
        return 0;
    }
    if (self->state == AGENT_STATE_DEFEATED) {
        return 0;
    }
    // Off the leash: disabled, no target, a switched collider going down, outside the zone, too far
    // above or below, or too far from home
    Collider* target = (Collider*)self->desc08()->selectTarget(self);
    s32 offLeash;
    if (self->disabled != 0 || target == NULL) {
        offLeash = 1;
    } else if (IsObjectOfKind(target, CLASS_SWITCHED_COLLIDER) != 0
               && ((SwitchedCollider*)target)->desc05()->getHitPhase((SwitchedCollider*)target) == CONE_GUARD_HIT_PHASE_DYING) {
        offLeash = 1;
    } else if (self->zone != NULL) {
        offLeash = TestPointAgainstObjectShape(self->zone, &target->worldPos) == 0;
    } else if (__builtin_fabsf(target->worldPos.z - self->initialPos.z) > self->leashHeight) {
        offLeash = 1;
    } else {
        u128 fromHome = Vu0::Sub(Vu0::Q(target->worldPos), Vu0::Q(self->initialPos));
        f32 distance = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(fromHome, fromHome)));
        offLeash = self->leashDistance < distance;
    }
    if (offLeash != 0) {
        self->engaged = 0;
        return 0;
    }
    // Engaged or launched (one doubleword test of both flags), it keeps seeing; otherwise the
    // target must be in the sight zone or the cone (a full half turn either way up close,
    // narrowing to farAngle at farRange), and not hidden
    if (self->engagedOrLaunched != 0) {
        return 1;
    }
    if (self->sightZone == NULL || TestPointAgainstObjectShape(self->sightZone, &target->worldPos) == 0) {
        u128 toTarget = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(target->worldPos));
        f32 distance = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(toTarget, toTarget)));
        if (!(distance < self->farRange)) {
            return 0;
        }
        // The widest bearing: nearAngle up close, blended linearly to farAngle at farRange
        f32 limit;
        if (distance < self->nearRange) {
            limit = self->nearAngle;
        } else {
            f32 t = (distance - self->nearRange) / (self->farRange - self->nearRange);
            limit = t * self->farAngle + (1.0f - t) * self->nearAngle;
        }
        if (!(__builtin_fabsf(ComputeAgentTargetBearing(self)) <= limit)) {
            return 0;
        }
    }
    if (IsPlayerHiddenFromAgent(self) != 0) {
        return 0;
    }
    self->engaged = 1;
    return 1;
}
