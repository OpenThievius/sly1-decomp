// SPDX-License-Identifier: CC0-1.0
// The file from 0x1B6EC8 to 0x1B7968 (its .data from 0x274620): the flashlight guard (class 0x09,
// FlashlightGuard), a guard that sees only what its beam takes in or what comes close to it. Its
// set-up, the look-at objects it turns its beam to in each state, its sight test, the aiming of
// the beam, its attack test, its answer to the squad's search poll and its freeze. Its end is an
// edge collider.cpp gives (layout/us/files.tsv). Retail shows no file edge between it and the
// state walker before it: their .data runs on with no padding of a file's own, neither has a
// static initializer, and this file has no .rodata, so the two could have been one file; the cut
// is by role, and it is a choice (matching/docs/AGENT_WORKFLOW.md, "Finding and proving a file").
// state_walker.cpp's last data (g_sjisCharRanges) is read by MapCharToCode, which ends at
// 0x1B5C40, and this file's first (g_flashlightSightPointsAlerted) by CanFlashlightGuardSeeTarget
// at 0x1B7280, so the cut could lie at any function start from 0x1B5C40 to 0x1B7280; it is at
// 0x1B6EC8, InitFlashlightGuard, where the class 0x09 methods begin
// (matching/config/us/methods.tsv). Its name is ours, after the class [inference: from its beam].
// Written for this project from what retail's code does.
#include "common.h"
#include "class_id.h"
#include "agent_state.h"
#include "attachment.h"
#include "globals.h"
#include "scaling_volume.h"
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

// The sound level a flashlight guard pushes while its target is near (CanFlashlightGuardSeeTarget):
// the bottom level, the one the player's sneak moves push (sound_level.h) [inference: the sneaking
// music players hear while Sly creeps up on a guard]. Nearness only drives this music: it does not
// make the guard see.
#define FLASHLIGHT_GUARD_NEAR_SOUND_LEVEL -20

extern u8 g_aimSwitchPoseSourceMethods[];

// The file's .data. The sight points, four (x, y, z, w) points in the target's own frame: below
// and above its center and to either side of it. A calm or searching guard tests a tight cross
// (20 below to 70 above, 30 to either side), an alerted one a wider one (80 below to 100 above,
// 70 to either side): any one of the four in clear view is enough, so once alerted the guard keeps
// Sly in sight behind cover that would have hidden him. g_defaultLookPoint's first point is 1000
// ahead of the guard, where the beam points when it has nothing to look at; no code reads the
// rest of the label.
f32 g_flashlightSightPointsAlerted[16] = { 0.0f, 0.0f, -80.0f, 0.0f, 0.0f, 0.0f, 100.0f, 0.0f, 0.0f, -70.0f, 40.0f, 0.0f, 0.0f, 70.0f, 40.0f, 0.0f };
f32 g_flashlightSightPointsCalm[16] = { 0.0f, 0.0f, -20.0f, 0.0f, 0.0f, 0.0f, 70.0f, 0.0f, 0.0f, -30.0f, 30.0f, 0.0f, 0.0f, 30.0f, 30.0f, 0.0f };
f32 g_defaultLookPoint[8] = { 1000.0f, 0.0f, 0.0f, 0.0f, 2.0f, -2.0f, 0.0f, 0.0f };

// Initializes the agent: close radius 2000, reach radius and heights 300, no close zone, no
// beam, and its 17 look entries set to id -1.
void InitFlashlightGuard(FlashlightGuard* self)
{
    InitAgent(self);
    self->closeRadius = 2000.0f;
    self->reachRadius = 300.0f;
    self->reachHeight = 300.0f;
    self->closeHeight = 300.0f;
    self->closeZoneId = -1;
    self->closeZone = NULL;
    for (s32 i = 16; i >= 0; i--) {
        self->lookEntries[i].id = -1;
    }
    self->beamId = -1;
}

// Finds the objects the flashlight guard uses: its 17 look-at entries by id (one per agent
// state), and, among the objects of class 0x60 in its group, the one that matches its beam id
// (the others are taken out); then attaches an aim pose source to the beam.
void ResolveFlashlightGuardObjects(FlashlightGuard* self)
{
    // The look entries, by id (-1: none).
    for (s32 j = 0; j < 17; j++) {
        IdObjectSlot* entry = &self->lookEntries[j];
        if (entry->id == -1) {
            entry->obj = NULL;
        } else {
            entry->obj = FindNearestObjectById(self->world, entry->id, self);
        }
    }

    // The beam: the class 0x60 object with the beam id; the others are taken out.
    PushBackMemoryMark();
    BaseObject* beam = NULL;
    s32 count = GatherObjectsOfClass(self->world, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_DESCENDANTS, CLASS_SCALING_VOLUME, self, 0, NULL);
    BaseObject** list = (BaseObject**)AllocateBackMemory(count * sizeof(BaseObject*));
    count = GatherObjectsOfClass(self->world, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_DESCENDANTS, CLASS_SCALING_VOLUME, self, count, list);
    if (count > 0) {
        do {
            if (MatchesObjectId(*list, self->beamId) != 0) {
                beam = *list;
            } else {
                (*list)->desc->removeFromParent(*list);
            }
            list++;
            count--;
        } while (count != 0);
    }
    self->beam = (ScalingVolume*)beam;
    PopBackMemoryMark();
    // An aim pose source turns the beam.
    if (self->beam != NULL) {
        self->beamAim = (AimAttachment*)CreatePoseSource(self->world, self->beam, (const AttachmentMethods*)g_aimSwitchPoseSourceMethods);
        self->beamAim->rotationMode = 2;
        self->beamAim->hasTarget = 1;
        self->beamAim->pitch.limitWords[1] = self->beamAim->pitch.limitWords[0] = 0;
        InsertAttachment(self->beam, self->beamAim);
        self->bindingObject = (s32)self->beam;
    }
}

// Sets the id of the look entry for one agent state (script setter); the index check's result
// is not used, the id is written either way.
void SetFlashlightGuardLookId(FlashlightGuard* self, s32 state, s32 id)
{
    IsAgentSlotIndex(state);
    self->lookEntries[state].id = id;
}

// Adds an object id to the agent's list of excluded objects (at most 4).
void AddFlashlightGuardExcludedId(FlashlightGuard* self, s32 id)
{
    s32 count = self->excludedCount;
    if (count >= 0 && count < 4) {
        self->excludedObjects[count].id = id;
        self->excludedCount = count + 1;
    }
}

// Starts the agent, resolves its objects, its close zone (by id, nearest group level) and each
// of its excluded objects (nearest group level, unattached ones too).
void StartFlashlightGuard(FlashlightGuard* self)
{
    StartAgent(self);
    ResolveFlashlightGuardObjects(self);
    if (self->closeZoneId != -1) {
        self->closeZone = (PlacedObject*)FindNearestObjectById(self->world, self->closeZoneId, self);
    }
    for (s32 i = 0; i < self->excludedCount; i++) {
        IdObjectSlot* excluded = &self->excludedObjects[i];
        excluded->obj = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, excluded->id, self);
    }
}

// Gather filter for the guard's sight lines: whether the collider counts as something that
// blocks them: not a part left out of queries, not part of a switched collider (Sly, the guards
// and the other characters) or of the decoy (class 0x4C), and not a descendant of one of the
// guard's excluded objects.
s32 IsFlashlightSightBlocker(FlashlightGuard* self, Collider* ent)
{
    if (ent->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) {
        return 0;
    }
    if (IsObjectOfKind(ent->root, CLASS_SWITCHED_COLLIDER) != 0) {
        return 0;
    }
    if (IsObjectOfKind(ent->root, CLASS_DECOY) != 0) {
        return 0;
    }
    for (s32 i = 0; i < self->excludedCount; i++) {
        if (IsObjectDescendantOf(ent, self->excludedObjects[i].obj) != 0) {
            return 0;
        }
    }
    return 1;
}

// Whether the guard sees its target (class 0x09's canSeeTarget): not while the scene hold is set
// (IsPadSelectFlagHeld) or the guard is blinded, hurt, defeated or without a beam. The point
// looked at is the target's feet. It must be inside the beam's volume or within reachRadius
// (horizontally) and reachHeight of the guard [inference: the close-range awareness that sees Sly
// from any side]; while the squad is not alerted a hidden player (IsPlayerHiddenFromAgent) is not
// seen; and a sight line from the guard (or its sightOrigin) to one of the four sight points
// around the target for the squad state must be clear of blockers (IsFlashlightSightBlocker).
s32 CanFlashlightGuardSeeTarget(FlashlightGuard* self)
{
    if (IsPadSelectFlagHeld(self->world) != 0 || self->blinded != 0) return 0;
    if (self->alwaysSees != 0) return 1;
    PlacedObject* target = (PlacedObject*)self->desc08()->selectTarget(self);
    if (target != NULL) {
        if (self->beam == NULL || self->state == AGENT_STATE_DEFEATED || self->state == AGENT_STATE_HURT) return 0;
        // The point looked at: a player's ground contact (or 70 below its center), else the
        // target's position.
        Vec4 lookPoint;
        if (IsObjectOfKind(target, CLASS_TURNING_COLLIDER) != 0) {
            if (((TurningCollider*)target)->groundContact != 0) {
                lookPoint = ((TurningCollider*)target)->groundContactPoint;
            } else {
                lookPoint = target->worldPos;
                lookPoint.z -= 70.0f;
            }
        } else {
            lookPoint = target->worldPos;
        }
        Vec4 delta;
        Vu0::Q(delta) = Vu0::Sub(Vu0::Q(lookPoint), Vu0::Q(self->worldPos));
        f32 horizontalDistance = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(delta), Vu0::Q(delta))));
        s32 near;
        if (self->closeZone != NULL) {
            near = TestPointAgainstObjectShape(self->closeZone, &lookPoint);
        } else {
            near = 0;
            if (horizontalDistance < self->closeRadius) {
                if (__builtin_fabsf(delta.z) < self->closeHeight) near = 1;
            }
        }
        // While the target is near, the guard holds a sound level of -20 pushed; it is removed
        // once the target is no longer near.
        if (near != 0) {
            if (self->soundLevel == NULL) self->soundLevel = PushSoundLevel(FLASHLIGHT_GUARD_NEAR_SOUND_LEVEL);
        } else {
            RemoveSoundLevelAndRecompute(self->soundLevel);
            self->soundLevel = NULL;
        }
        // Outside the beam, the target must be within the guard's reach.
        if (IsPointInsideObjectFaces(self->beam, &lookPoint) == 0) {
            if (self->reachRadius < horizontalDistance) return 0;
            if (self->reachHeight < __builtin_fabsf(delta.z)) return 0;
        }
        s32 squadState = GetGuardSquadState(self);
        if ((self->sightFlags & FLASHLIGHT_SIGHT_FLAG_IGNORES_HIDING) == 0) {
            if (squadState != AGENT_SQUAD_STATE_ALERTED) {
                if (IsPlayerHiddenFromAgent(self) != 0) return 0;
            }
        }
        if (self->sightFlags & FLASHLIGHT_SIGHT_FLAG_NO_LINE_OF_SIGHT) return 1;
        // Sight lines from the guard to four points around the target, for the squad state; any
        // unblocked one sees it.
        f32* pointTable;
        s32 pointCount;
        switch (squadState) {
        case AGENT_SQUAD_STATE_ALERTED:
            pointTable = g_flashlightSightPointsAlerted;
            pointCount = 4;
            break;
        case AGENT_SQUAD_STATE_CALM:
        case AGENT_SQUAD_STATE_SEARCHING:
            pointTable = g_flashlightSightPointsCalm;
            pointCount = 4;
            break;
        }
        Vec4* eye = self->sightOrigin != NULL ? &self->sightOrigin->worldPos : &self->worldPos;
        PushBackMemoryMark();
        Vec4 boxMin = *eye;
        Vec4 boxMax = *eye;
        Vec4* points = (Vec4*)AllocateBackMemory(pointCount * sizeof(Vec4));
        s32 blockerCount;
        Collider** blockers;
        s32 i;
        // The points in the world, and the box around them and the eye to gather blockers in.
        for (i = 0; i < pointCount; i++) {
            TransformPointBetweenFrames(target, NULL, (Vec4*)(pointTable + i * 4), &points[i]);
            Vu0::Q(boxMin) = Vu0::Min(Vu0::Q(boxMin), Vu0::Q(points[i]));
            Vu0::Q(boxMax) = Vu0::Max(Vu0::Q(boxMax), Vu0::Q(points[i]));
        }
        GatherCollidersInBox(self->world, NULL, &boxMin, &boxMax, (s32 (*)(void*, Collider*))IsFlashlightSightBlocker, self, &blockerCount, &blockers);
        for (i = 0; i < pointCount; i++) {
            if (FindNearestSpanObject(0, eye, &points[i], blockerCount, blockers, NULL) == NULL) break;
        }
        PopBackMemoryMark();
        if (i < pointCount) return 1;
    }
    return 0;
}

// Updates the agent, then aims its pose.
void UpdateFlashlightGuard(FlashlightGuard* self, f32 dt)
{
    UpdateAgent(self, dt);
    AimFlashlightBeam(self);
}

// Aims the beam each frame: at its look target, at a point ahead of the guard, or at the guard's
// own target, by the squad state, and sets the beam's target scale to 1.0, 1.3 or 0.1 for the
// state.
void AimFlashlightBeam(FlashlightGuard *self)
{
    if (self->beam == NULL) {
        return;
    }
    AimAttachment* aim = self->beamAim;
    s32 squadState = GetGuardSquadState(self);
    f32 beamScale;
    switch (squadState) {
    // Calm or searching: the look target or straight ahead; the beam widens while searching.
    case AGENT_SQUAD_STATE_CALM:
    case AGENT_SQUAD_STATE_SEARCHING:
        if (self->lookTarget != NULL) {
            aim->target = self->lookTarget;
            aim->point = g_zeroVector;
        } else {
            aim->target = self;
            aim->point = *(Vec4*)g_defaultLookPoint;
        }
        beamScale = 1.3f;
        if (squadState == AGENT_SQUAD_STATE_CALM) {
            beamScale = 1.0f;
        }
        break;
    // Alerted: the look target, else ahead when facing is blocked, else the guard's target.
    case AGENT_SQUAD_STATE_ALERTED:
        if (self->lookTarget != NULL) {
            aim->target = self->lookTarget;
            aim->point = g_zeroVector;
        } else if (IsAgentFacingBlocked(self) != 0) {
            aim->target = self;
            aim->point = *(Vec4*)g_defaultLookPoint;
        } else {
            void* target = self->desc08()->selectTarget(self);
            if (target != NULL) {
                aim->target = (BaseObject*)target;
                aim->point = g_zeroVector;
            } else {
                aim->target = self;
                aim->point = *(Vec4*)g_defaultLookPoint;
            }
        }
        beamScale = 1.3f;
        break;
    // No squad: ahead, with the beam shrunk.
    case AGENT_SQUAD_STATE_EMPTY:
        aim->target = self;
        aim->point = *(Vec4*)g_defaultLookPoint;
        beamScale = 0.1f;
        break;
    }
    self->beam->targetScale = beamScale;
}

// After the base state entry: the search state resets the clip-end count, the defeated state
// takes the beam out and releases the sound level; the look target is then the object of the
// look entry for the new state.
void EnterFlashlightGuardState(FlashlightGuard* self, s32 evt, Animation* arg)
{
    EnterAgentState(self, evt, arg);
    switch (self->state) {
    case AGENT_STATE_SEARCH:
        self->searchLoopCount = 0;
        break;
    case AGENT_STATE_DEFEATED: {
        BaseObject* beam = self->beam;
        if (beam != NULL) {
            beam->desc->removeFromParent(beam);
        }
        ReleaseSoundLevel(self->soundLevel);
        self->soundLevel = NULL;
        break;
    }
    }
    self->lookTarget = self->lookEntries[self->state].obj;
}

// Attacks only what the agent's test allows (CanAgentAttackTarget) and the guard also sees
// (canSeeTarget, CanFlashlightGuardSeeTarget): it does not fire at Sly behind cover.
s32 CanFlashlightGuardAttackTarget(FlashlightGuard* self)
{
    if (CanAgentAttackTarget(self) == 0) {
        return 0;
    }
    return self->desc08()->canSeeTarget(self);
}

// The guard's answer to its squad's search poll: done once defeated; while searching, once its
// search clip has looped, done, and after more than 5 s in the state the search is over for the
// whole squad; otherwise still searching.
s32 AnswerFlashlightGuardSearchPoll(FlashlightGuard* self)
{
    if (self->state == AGENT_STATE_DEFEATED) {
        return AGENT_SEARCH_DONE;
    }
    if (self->state == AGENT_STATE_SEARCH && self->searchLoopCount > 0) {
        if (5.0f < g_gameTime - self->stateTime) {
            return AGENT_SEARCH_OVER_NOW;
        }
        return AGENT_SEARCH_DONE;
    }
    return AGENT_SEARCH_GOING_ON;
}

// After the base handling, a loop of the state clip (the state player's
// OBJECT_NOTIFY_ANIMATION_LOOPED) counts in searchLoopCount.
void HandleFlashlightGuardNotification(FlashlightGuard* self, s32 code, void* req)
{
    HandleAgentNotification(self, code, (ObjectNotice*)req);
    if (code == OBJECT_NOTIFY_ANIMATION_LOOPED) {
        if (req == self->statePlayer) {
            self->searchLoopCount++;
        }
    }
}

// Freezes or unfreezes the collider; freezing also releases the agent's sound level.
void SetFlashlightGuardFrozen(FlashlightGuard* self, s32 frozen)
{
    SetColliderFrozen(self, frozen);
    if (frozen != 0) {
        ReleaseSoundLevel(self->soundLevel);
        self->soundLevel = NULL;
    }
}
