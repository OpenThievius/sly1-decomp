// SPDX-License-Identifier: CC0-1.0
// The flashlight guard, a guard that sees only what the beam of its flashlight takes in or what comes close
// to it, and the aiming of that beam.
#include "common.h"
#include "class_id.h"
#include "agent_state.h"
#include "pose_source.h"
#include "controllable.h"
#include "flashlight_beam.h"
#include "game_clock.h"
#include "object_finder.h"
#include "vu0.h"
#include "functions/agent.h"
#include "functions/base_object.h"
#include "functions/effect_spawner.h"
#include "functions/signal_repeater.h"
#include "functions/game_progress.h"
#include "functions/placed_object.h"
#include "functions/sound_system.h"
#include "functions/flashlight_guard.h"
#include "functions/collider_span.h"
#include "functions/heap.h"
#include "functions/pose_source.h"
#include "functions/world.h"
#include "functions/class_descriptors.h"
#include "functions/global_tables.h"
#include "libm.h"
#include "sound_level.h"

// The level of the music that plays while Sly sneaks near a guard.
#define FLASHLIGHT_GUARD_SNEAK_SOUND_LEVEL SOUND_LEVEL_MIN
#define FLASHLIGHT_SIGHT_POINT_COUNT 4
#define FLASHLIGHT_SEE_THROUGH_ID_LIMIT 4   // the most a level may add, one less than the guard holds

// The points on its target that a guard looks for: below its center, above it and to either side. One in clear
// view is enough. An alerted guard looks further out, so that a target it chases cannot hide where it could
// have before.
Vec4 g_flashlightSightPointsAlerted[FLASHLIGHT_SIGHT_POINT_COUNT] = {
    { 0.0f, 0.0f, -80.0f, 0.0f },
    { 0.0f, 0.0f, 100.0f, 0.0f },
    { 0.0f, -70.0f, 40.0f, 0.0f },
    { 0.0f, 70.0f, 40.0f, 0.0f }
};
Vec4 g_flashlightSightPointsCalm[FLASHLIGHT_SIGHT_POINT_COUNT] = {
    { 0.0f, 0.0f, -20.0f, 0.0f },
    { 0.0f, 0.0f, 70.0f, 0.0f },
    { 0.0f, -30.0f, 30.0f, 0.0f },
    { 0.0f, 30.0f, 30.0f, 0.0f }
};
// Where the beam points when there is nothing to look at: straight ahead of the guard. The second is unused.
Vec4 g_defaultLookPoint[] = { { 1000.0f, 0.0f, 0.0f, 0.0f }, { 2.0f, -2.0f, 0.0f, 0.0f } };

void InitFlashlightGuard(FlashlightGuard* self)
{
    InitAgent(self);
    self->sneakMusicRadius = 2000.0f;
    self->reachRadius = 300.0f;
    self->reachHeight = 300.0f;
    self->sneakMusicHeight = 300.0f;
    self->sneakMusicZoneId = OBJECT_ID_NONE;
    self->sneakMusicZone = NULL;
    for (s32 i = AGENT_STATE_COUNT - 1; i >= 0; i--) {
        self->stateLookTargets[i].id = OBJECT_ID_NONE;
    }
    self->beamId = OBJECT_ID_NONE;
}

// Finds what the guard looks at in each state and its beam, and creates the aim that turns the beam. Of
// several beams under the guard, only the one with beamId stays in the world.
void ResolveFlashlightGuardLinks(FlashlightGuard* self)
{
    for (s32 j = 0; j < AGENT_STATE_COUNT; j++) {
        IdObjectSlot* entry = &self->stateLookTargets[j];
        if (entry->id == OBJECT_ID_NONE) {
            entry->obj = NULL;
        } else {
            entry->obj = FindNearestObjectById(self->world, entry->id, self);
        }
    }

    PushBackMemoryMark();
    BaseObject* beam = NULL;
    s32 count = GatherObjectsOfClass(self->world, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_DESCENDANTS,
                                     CLASS_FLASHLIGHT_BEAM, self, 0, NULL);
    BaseObject** beams = (BaseObject**)AllocateBackMemory(count * sizeof(BaseObject*));
    count = GatherObjectsOfClass(self->world, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_DESCENDANTS,
                                 CLASS_FLASHLIGHT_BEAM, self, count, beams);
    for (s32 i = 0; i < count; i++) {
        if (MatchesObjectId(beams[i], self->beamId) != 0) {
            beam = beams[i];
        } else {
            beams[i]->desc->removeFromParent(beams[i]);
        }
    }
    self->beam = (FlashlightBeam*)beam;
    PopBackMemoryMark();
    if (self->beam) {
        self->beamAim = (TargetAimPoseSource*)CreatePoseSource(self->world, self->beam, &g_targetAimPoseSourceMethods);
        self->beamAim->rotationMode = POSE_SOURCE_MODE_SNAP;
        self->beamAim->hasTarget = 1;
        self->beamAim->pitch.limitWords[1] = self->beamAim->pitch.limitWords[0] = 0;
        InsertPoseSource(self->beam, self->beamAim);
        self->clipBinding.object = self->beam;
    }
}

// Sets what the guard looks at in a state.
void SetFlashlightGuardLookTargetId(FlashlightGuard* self, s32 state, s32 id)
{
    IsAgentStateIndex(state); // Bug: the answer is ignored.
    self->stateLookTargets[state].id = id;
}

void AddFlashlightGuardSeeThroughId(FlashlightGuard* self, s32 id)
{
    s32 count = self->seeThroughCount;
    if (count >= 0 && count < FLASHLIGHT_SEE_THROUGH_ID_LIMIT) {
        self->seeThroughObjects[count].id = id;
        self->seeThroughCount = count + 1;
    }
}

void StartFlashlightGuard(FlashlightGuard* self)
{
    StartAgent(self);
    ResolveFlashlightGuardLinks(self);
    if (self->sneakMusicZoneId != OBJECT_ID_NONE) {
        self->sneakMusicZone = (PlacedObject*)FindNearestObjectById(self->world, self->sneakMusicZoneId, self);
    }
    for (s32 i = 0; i < self->seeThroughCount; i++) {
        IdObjectSlot* object = &self->seeThroughObjects[i];
        object->obj = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, object->id, self);
    }
}

// Whether the collider blocks the guard's sight. Characters, the decoy and the see-through objects do not.
s32 IsFlashlightSightBlocker(FlashlightGuard* self, Collider* collider)
{
    if (collider->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) {
        return 0;
    }
    if (IsObjectOfKind(collider->root, CLASS_CONTROLLABLE)) {
        return 0;
    }
    if (IsObjectOfKind(collider->root, CLASS_DECOY)) {
        return 0;
    }
    for (s32 i = 0; i < self->seeThroughCount; i++) {
        if (IsObjectDescendantOf(collider, self->seeThroughObjects[i].obj)) {
            return 0;
        }
    }
    return 1;
}

// Whether the guard sees its target: the target's feet have to be in the beam or close to the guard, and one
// of its sight points in clear view. Also plays the sneaking music while the target is near.
s32 CanFlashlightGuardSeeTarget(FlashlightGuard* self)
{
    if (IsPadSelectFlagHeld(self->world) || self->blinded != 0) {
        return 0;
    }
    if (self->alwaysSees != 0) {
        return 1;
    }
    PlacedObject* target = self->descriptor()->selectTarget(self);
    if (target) {
        if (!self->beam || self->state == AGENT_STATE_DEFEATED || self->state == AGENT_STATE_HURT) {
            return 0;
        }
        // The feet: the point on the ground, or 70 below the center in the air. Another target's center.
        Vec4 feet;
        if (IsObjectOfKind(target, CLASS_CHARACTER)) {
            if (((Character*)target)->groundContact != 0) {
                feet = ((Character*)target)->groundContactPoint;
            } else {
                feet = target->worldPos;
                feet.z -= 70.0f;
            }
        } else {
            feet = target->worldPos;
        }
        Vec4 delta;
        Vu0::Q(delta) = Vu0::Sub(Vu0::Q(feet), Vu0::Q(self->worldPos));
        f32 horizontalDistance = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(delta), Vu0::Q(delta))));
        s32 near;
        if (self->sneakMusicZone) {
            near = IsPointInsideObjectShape(self->sneakMusicZone, &feet);
        } else {
            near = horizontalDistance < self->sneakMusicRadius && fabsf(delta.z) < self->sneakMusicHeight;
        }
        if (near != 0) {
            if (!self->sneakSoundLevel) {
                self->sneakSoundLevel = PushSoundLevel(FLASHLIGHT_GUARD_SNEAK_SOUND_LEVEL);
            }
        } else {
            ReleaseSoundLevelGradually(self->sneakSoundLevel);
            self->sneakSoundLevel = NULL;
        }
        if (!IsPointInFlashlightBeam(self->beam, &feet)) {
            if (self->reachRadius < horizontalDistance) {
                return 0;
            }
            if (self->reachHeight < fabsf(delta.z)) {
                return 0;
            }
        }
        s32 squadState = GetAgentSquadState(self);
        if ((self->sightFlags & FLASHLIGHT_SIGHT_FLAG_IGNORES_HIDING) == 0 && squadState != GUARD_SQUAD_STATE_ALERTED) {
            if (IsPlayerHiddenFromAgent(self)) {
                return 0;
            }
        }
        if (self->sightFlags & FLASHLIGHT_SIGHT_FLAG_NO_LINE_OF_SIGHT) {
            return 1;
        }
        Vec4* localPoints;
        s32 pointCount;
        switch (squadState) {
        case GUARD_SQUAD_STATE_ALERTED:
            localPoints = g_flashlightSightPointsAlerted;
            pointCount = FLASHLIGHT_SIGHT_POINT_COUNT;
            break;
        case GUARD_SQUAD_STATE_CALM:
        case GUARD_SQUAD_STATE_SEARCHING:
            localPoints = g_flashlightSightPointsCalm;
            pointCount = FLASHLIGHT_SIGHT_POINT_COUNT;
            break;
        }
        Vec4* eye = self->sightOrigin ? &self->sightOrigin->worldPos : &self->worldPos;
        PushBackMemoryMark();
        Vec4 boxMin = *eye;
        Vec4 boxMax = *eye;
        Vec4* points = (Vec4*)AllocateBackMemory(pointCount * sizeof(Vec4));
        s32 blockerCount;
        Collider** blockers;
        s32 i;
        for (i = 0; i < pointCount; i++) {
            TransformPointBetweenFrames(target, NULL, &localPoints[i], &points[i]);
            Vu0::Q(boxMin) = Vu0::Min(Vu0::Q(boxMin), Vu0::Q(points[i]));
            Vu0::Q(boxMax) = Vu0::Max(Vu0::Q(boxMax), Vu0::Q(points[i]));
        }
        GatherCollidersInBox(self->world, NULL, &boxMin, &boxMax, (ColliderFilterFn)IsFlashlightSightBlocker, self,
                             &blockerCount, &blockers);
        for (i = 0; i < pointCount; i++) {
            if (!FindFirstColliderOnSegment(0, eye, &points[i], blockerCount, blockers, NULL)) {
                break;
            }
        }
        PopBackMemoryMark();
        if (i < pointCount) {
            return 1;
        }
    }
    return 0;
}

void UpdateFlashlightGuard(FlashlightGuard* self, f32 dt)
{
    UpdateAgent(self, dt);
    AimFlashlightBeam(self);
}

// Points the beam at what the guard looks at in its state or, without such an object, at the target of an
// alerted guard and straight ahead otherwise. The beam is wider while the squad is on the lookout.
void AimFlashlightBeam(FlashlightGuard* self)
{
    if (!self->beam) {
        return;
    }
    TargetAimPoseSource* aim = self->beamAim;
    s32 squadState = GetAgentSquadState(self);
    f32 beamScale;
    switch (squadState) {
    case GUARD_SQUAD_STATE_CALM:
    case GUARD_SQUAD_STATE_SEARCHING:
        if (self->lookTarget) {
            aim->target = self->lookTarget;
            aim->point = g_zeroVector;
        } else {
            aim->target = self;
            aim->point = g_defaultLookPoint[0];
        }
        beamScale = 1.3f;
        if (squadState == GUARD_SQUAD_STATE_CALM) {
            beamScale = 1.0f;
        }
        break;
    case GUARD_SQUAD_STATE_ALERTED:
        if (self->lookTarget) {
            aim->target = self->lookTarget;
            aim->point = g_zeroVector;
        } else if (IsAgentFacingBlocked(self)) {
            aim->target = self;
            aim->point = g_defaultLookPoint[0];
        } else {
            PlacedObject* target = self->descriptor()->selectTarget(self);
            if (target) {
                aim->target = target;
                aim->point = g_zeroVector;
            } else {
                aim->target = self;
                aim->point = g_defaultLookPoint[0];
            }
        }
        beamScale = 1.3f;
        break;
    case GUARD_SQUAD_STATE_EMPTY:
        aim->target = self;
        aim->point = g_defaultLookPoint[0];
        beamScale = 0.1f;
        break;
    }
    self->beam->targetScale = beamScale;
}

void EnterFlashlightGuardState(FlashlightGuard* self, s32 previousState, Animation* clip)
{
    EnterAgentState(self, previousState, clip);
    switch (self->state) {
    case AGENT_STATE_SEARCH:
        self->searchLoopCount = 0;
        break;
    case AGENT_STATE_DEFEATED: {
        BaseObject* beam = self->beam;
        if (beam) {
            beam->desc->removeFromParent(beam);
        }
        ReleaseSoundLevel(self->sneakSoundLevel);
        self->sneakSoundLevel = NULL;
        break;
    }
    }
    self->lookTarget = self->stateLookTargets[self->state].obj;
}

// A flashlight guard does not attack a target that it cannot see.
s32 CanFlashlightGuardAttackTarget(FlashlightGuard* self)
{
    if (!CanAgentAttackTarget(self)) {
        return 0;
    }
    return self->descriptor()->canSeeTarget(self);
}

// Tells the squad how the guard's search is going: done once its search clip has looped, and over for the
// whole squad once it has also searched for 5 seconds.
s32 AnswerFlashlightGuardSearchPoll(FlashlightGuard* self)
{
    if (self->state == AGENT_STATE_DEFEATED) {
        return AGENT_SEARCH_DONE;
    }
    if (self->state == AGENT_STATE_SEARCH && self->searchLoopCount > 0) {
        if (g_gameTime - self->stateTime > 5.0f) {
            return AGENT_SEARCH_OVER_NOW;
        }
        return AGENT_SEARCH_DONE;
    }
    return AGENT_SEARCH_GOING_ON;
}

void HandleFlashlightGuardNotification(FlashlightGuard* self, s32 kind, void* arg)
{
    HandleAgentNotification(self, kind, (ObjectNotice*)arg);
    if (kind == OBJECT_NOTIFY_ANIMATION_LOOPED && arg == self->statePlayer) {
        self->searchLoopCount++;
    }
}

void SetFlashlightGuardFrozen(FlashlightGuard* self, s32 frozen)
{
    SetColliderFrozen(self, frozen);
    if (frozen != 0) {
        ReleaseSoundLevel(self->sneakSoundLevel);
        self->sneakSoundLevel = NULL;
    }
}
