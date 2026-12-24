// SPDX-License-Identifier: CC0-1.0
// The flashlight guard, a guard that sees only what the beam of its flashlight takes in or what comes close
// to it, and the aiming of that beam.
#include "common.h"
#include "class_id.h"
#include "agent_state.h"
#include "pose_source.h"
#include "flashlight_guard.h"
#include "flashlight_beam.h"
#include "game_clock.h"
#include "object_finder.h"
#include "vu0.h"
#include "functions/agent.h"
#include "functions/base_object.h"
#include "functions/object_finder.h"
#include "functions/flashlight_beam.h"
#include "functions/game_clock.h"
#include "functions/signal_repeater.h"
#include "functions/activation_group.h"
#include "functions/placed_object.h"
#include "functions/object_class.h"
#include "functions/sound_system.h"
#include "functions/flashlight_guard.h"
#include "functions/collider_span.h"
#include "functions/heap.h"
#include "functions/pose_source.h"
#include "functions/world.h"
#include "functions/world_builtins.h"
#include "functions/class_descriptors.h"
#include "functions/global_tables.h"
#include "libm.h"
#include "sound_level.h"

#define FLASHLIGHT_SIGHT_POINT_COUNT 4
#define FLASHLIGHT_SEE_THROUGH_ID_LIMIT (FLASHLIGHT_SEE_THROUGH_CAPACITY - 1) // the most a level may add
#define TARGET_CENTER_HEIGHT 70.0f          // of a character's center over its feet
#define BEAM_SCALE_LOOKOUT 1.3f             // the beam's scale while the squad searches or is alerted
#define BEAM_SCALE_NO_SQUAD 0.1f
#define SEARCH_MIN_SECONDS 5.0f             // how long one guard searches before it calls the search off for all

// The points on its target that a guard looks for: below its center, above it and to either side. One in clear
// view is enough. The points of an alerted guard lie further out.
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
    for (s32 i = 0; i < AGENT_STATE_COUNT; i++) {
        self->stateLookTargets[i].id = OBJECT_ID_NONE;
    }
    self->beamId = OBJECT_ID_NONE;
}

// Finds what the guard looks at in each state and its beam, and creates the aim that turns the beam. Of
// several beams under the guard, only the one with beamId stays in the world.
void ResolveFlashlightGuardLinks(FlashlightGuard* self)
{
    for (s32 i = 0; i < AGENT_STATE_COUNT; i++) {
        IdObjectSlot* entry = &self->stateLookTargets[i];
        if (entry->id == OBJECT_ID_NONE) {
            entry->obj = NULL;
        } else {
            entry->obj = FindNearestObjectById(self->world, entry->id, self);
        }
    }

    PushBackMemoryMark();
    FlashlightBeam* beam = NULL;
    s32 count = GatherObjectsOfClass(self->world, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_DESCENDANTS,
                                     CLASS_FLASHLIGHT_BEAM, self, 0, NULL);
    BaseObject** beams = (BaseObject**)AllocateBackMemory(count * sizeof(BaseObject*));
    count = GatherObjectsOfClass(self->world, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_DESCENDANTS,
                                 CLASS_FLASHLIGHT_BEAM, self, count, beams);
    for (s32 i = 0; i < count; i++) {
        if (MatchesObjectId(beams[i], self->beamId)) {
            beam = (FlashlightBeam*)beams[i];
        } else {
            beams[i]->desc->removeFromParent(beams[i]);
        }
    }
    self->beam = beam;
    PopBackMemoryMark();
    if (self->beam) {
        self->beamAim = (TargetAimPoseSource*)CreatePoseSource(self->world, self->beam, &g_targetAimPoseSourceMethods);
        self->beamAim->rotationMode = POSE_SOURCE_MODE_SNAP;
        self->beamAim->hasTarget = 1;
        self->beamAim->pitch.limits.Set(0.0f, 0.0f);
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
    if ((u32)self->seeThroughCount < FLASHLIGHT_SEE_THROUGH_ID_LIMIT) {
        self->seeThroughObjects[self->seeThroughCount++].id = id;
    }
}

void StartFlashlightGuard(FlashlightGuard* self)
{
    StartAgent(self);
    ResolveFlashlightGuardLinks(self);
    if (self->sneakMusicZoneId != OBJECT_ID_NONE) {
        self->sneakMusicZone = (ZoneShape*)FindNearestObjectById(self->world, self->sneakMusicZoneId, self);
    }
    for (s32 i = 0; i < self->seeThroughCount; i++) {
        IdObjectSlot* object = &self->seeThroughObjects[i];
        object->obj = FindNearestObjectEvenUnattached(self, object->id);
    }
}

// Whether the collider blocks the guard's sight. The controllables (Sly, the machines and every agent), the decoy, the
// see-through objects and the parts that nothing can touch do not.
s32 IsFlashlightSightBlocker(FlashlightGuard* self, Collider* collider)
{
    if (collider->partUntouchable) {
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

// Finds the feet of a target: the point on the ground or, in the air, TARGET_CENTER_HEIGHT below the center. A target
// that is no character has only its center.
static inline void FindTargetFeet(PlacedObject* target, Vec4* feet)
{
    if (IsObjectOfKind(target, CLASS_CHARACTER)) {
        Character* character = (Character*)target;
        if (character->groundContact) {
            *feet = character->groundContactPoint;
        } else {
            *feet = target->worldPos;
            feet->z -= TARGET_CENTER_HEIGHT;
        }
    } else {
        *feet = target->worldPos;
    }
}

// Plays the sneaking music while the target is near: in the music's zone or, without one, within its radius and height.
// delta is the way from the guard to the target's feet, horizontalDistance its length along the ground.
static inline void UpdateSneakMusic(FlashlightGuard* self, Vec4* feet, f32 horizontalDistance, const Vec4& delta)
{
    s32 near;
    if (self->sneakMusicZone) {
        near = IsPointInsideZoneShape(self->sneakMusicZone, feet);
    } else {
        near = horizontalDistance < self->sneakMusicRadius && fabsf(delta.z) < self->sneakMusicHeight;
    }
    if (near != 0) {
        if (!self->sneakSoundLevel) {
            self->sneakSoundLevel = PushSoundLevel(SOUND_LEVEL_MIN);
        }
    } else {
        ReleaseSoundLevelGradually(self->sneakSoundLevel);
        self->sneakSoundLevel = NULL;
    }
}

// Returns the points of the target to look for in the squad's state, and how many there are.
static inline Vec4* GetSightPoints(s32 squadState, s32* count)
{
    Vec4* points;
    switch (squadState) {
    case GUARD_SQUAD_STATE_ALERTED:
        points = g_flashlightSightPointsAlerted;
        *count = ARRAY_COUNT(g_flashlightSightPointsAlerted);
        break;
    case GUARD_SQUAD_STATE_CALM:
    case GUARD_SQUAD_STATE_SEARCHING:
        points = g_flashlightSightPointsCalm;
        *count = ARRAY_COUNT(g_flashlightSightPointsCalm);
        break;
    }
    return points;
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
        Vec4 feet;
        FindTargetFeet(target, &feet);
        Vec4 delta;
        Vu0::Q(delta) = Vu0::Sub(Vu0::Q(feet), Vu0::Q(self->worldPos));
        f32 horizontalDistance = Vu0::ToFloat(Vu0::LengthXY(Vu0::Q(delta)));
        UpdateSneakMusic(self, &feet, horizontalDistance, delta);
        if (!IsPointInFlashlightBeam(self->beam, &feet)
            && (self->reachRadius < horizontalDistance || self->reachHeight < fabsf(delta.z))) {
            return 0;
        }
        s32 squadState = GetAgentSquadState(self);
        if ((self->sightFlags & FLASHLIGHT_SIGHT_FLAG_IGNORES_HIDING) == 0 && squadState != GUARD_SQUAD_STATE_ALERTED
            && IsPlayerHiddenFromAgent(self)) {
            return 0;
        }
        if (self->sightFlags & FLASHLIGHT_SIGHT_FLAG_NO_LINE_OF_SIGHT) {
            return 1;
        }
        s32 pointCount;
        Vec4* localPoints = GetSightPoints(squadState, &pointCount);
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

// Stops the sneaking music at once.
static inline void StopSneakMusic(FlashlightGuard* self)
{
    ReleaseSoundLevel(self->sneakSoundLevel);
    self->sneakSoundLevel = NULL;
}

// Points the beam at the center of an object.
static inline void PointBeamAtCenter(TargetAimPoseSource* aim, BaseObject* target)
{
    aim->target = target;
    aim->point = g_zeroVector;
}

// Points the beam straight ahead of the guard.
static inline void PointBeamAhead(FlashlightGuard* self, TargetAimPoseSource* aim)
{
    aim->target = self;
    aim->point = g_defaultLookPoint[0];
}

// Points the beam at what the guard looks at in its state or, without such an object, at the target of an
// alerted guard that is free to turn, and straight ahead otherwise. The beam is larger while the squad
// searches or is alerted.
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
            PointBeamAtCenter(aim, self->lookTarget);
        } else {
            PointBeamAhead(self, aim);
        }
        beamScale = squadState == GUARD_SQUAD_STATE_CALM ? 1.0f : BEAM_SCALE_LOOKOUT;
        break;
    case GUARD_SQUAD_STATE_ALERTED:
        if (self->lookTarget) {
            PointBeamAtCenter(aim, self->lookTarget);
        } else if (IsAgentFacingBlocked(self)) {
            PointBeamAhead(self, aim);
        } else {
            PlacedObject* target = self->descriptor()->selectTarget(self);
            if (target) {
                PointBeamAtCenter(aim, target);
            } else {
                PointBeamAhead(self, aim);
            }
        }
        beamScale = BEAM_SCALE_LOOKOUT;
        break;
    case GUARD_SQUAD_STATE_EMPTY:
        PointBeamAhead(self, aim);
        beamScale = BEAM_SCALE_NO_SQUAD;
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
    case AGENT_STATE_DEFEATED:
        if (self->beam) {
            self->beam->desc->removeFromParent(self->beam);
        }
        StopSneakMusic(self);
        break;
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
// whole squad once it has also searched for SEARCH_MIN_SECONDS.
s32 AnswerFlashlightGuardSearchPoll(FlashlightGuard* self)
{
    if (self->state == AGENT_STATE_DEFEATED) {
        return AGENT_SEARCH_DONE;
    }
    if (self->state == AGENT_STATE_SEARCH && self->searchLoopCount > 0) {
        if (g_gameClock.time - self->stateTime > SEARCH_MIN_SECONDS) {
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
        StopSneakMusic(self);
    }
}
