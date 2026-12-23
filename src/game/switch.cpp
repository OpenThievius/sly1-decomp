// SPDX-License-Identifier: CC0-1.0
// The triggers with the two colliders built on them, the switch (switch.h) and the trigger volume
// (trigger_volume.h).
#include "common.h"
#include "collider.h"
#include "class_id.h"
#include "game_clock.h"
#include "list_iter.h"
#include "switch.h"
#include "trigger_volume.h"
#include "player.h"
#include "vehicle.h"
#include "object_event.h"
#include "vu0.h"
#include "list_walk.h"
#include "animation.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/object_finder.h"
#include "functions/signal_repeater.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/transform_object.h"
#include "functions/point_object.h"
#include "functions/step_sequence.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/controllable.h"
#include "functions/switch.h"
#include "functions/face_tree.h"
#include "functions/object_properties.h"
#include "functions/world.h"
#include "functions/placed_object.h"
#include "functions/animation.h"
#include "functions/object_class.h"
#include "functions/arccosine.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_move.h"
#include "functions/object_list.h"
#include "functions/player.h"
#include "player_state.h"
#include "math_constants.h"
#include "object_finder.h"
#include "level_data_ids.h"
#include "state_walker.h"
#include "sound_effect.h"
#include "sound_effect_id.h"

#define SWITCH_POINT_NEAR 2.0f              // how near a point counts as reached
#define SWITCH_ANGLE_NEAR 0.1f              // how near a rotation counts as reached (radians)
#define SWITCH_WALL_SLACK 1e-4f             // how far past a limit before a wall contact is made
#define SWITCH_AXIS_PICK 0.9f               // a hinge axis this close to X or Y is taken as that axis
#define SWITCH_TIP_LENGTH 100.0f            // how far out the limit test points are

// The state of the disc's sector check (disc_access.cpp).
s32 g_discSectorCheckState = 0;

// The pass of the world's queued calls a trigger turned on before a reload is restored in, after the
// level has settled.
#define TRIGGER_RESTORE_PASS 0xC

// Finds the clips one side of a trigger lists, looking from context, and starts each.
void FindTriggerClips(World* world, TriggerClips* side, BaseObject* context)
{
    s32 count = side->ids.count;
    s32* ids = side->ids.values;
    for (s32 i = 0; i < count; i++) {
        BaseObject* clip = FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, ids[i], context);
        if (clip) {
            AddTriggerClip(side, clip);
            StartAndDetachObject(clip);
        }
    }
}

// Whether an object has one of the ids of a list.
s32 IsObjectInIdList(TriggerIdList* list, BaseObject* object)
{
    s32* ids = list->values;
    for (s32 i = list->count - 1; i >= 0; i--) {
        if (MatchesObjectId(object, ids[i]) != 0) {
            return 1;
        }
    }
    return 0;
}

// Adds a clip to one side of a trigger. Returns false once the side is full.
// Bug: the callers ignore the result, so further clips are written past the list.
bool AddTriggerClip(TriggerClips* side, BaseObject* clip)
{
    side->clips.values[side->clips.count++] = clip;
    return side->clips.count < TRIGGER_CLIP_CAPACITY;
}

// Adds a clip's id to a list. Returns false once the list is full.
// Bug: the callers ignore the result, so further ids are written past the list.
bool AddTriggerClipId(TriggerIdList* list, s32 id)
{
    list->values[list->count++] = id;
    return list->count < TRIGGER_CLIP_CAPACITY;
}

void InitTrigger(Trigger* self)
{
    self->flagIndex = TakeFlagTableIndex(&g_flagTable);
    self->sequenceId = OBJECT_ID_NONE;
}

// Loads the trigger of a collider: the clips among the collider's children that neither side lists
// play on turning on.
void LoadTrigger(Trigger* self, Collider* collider)
{
    ListWalk walk(&collider->children);
    self->owner = collider;
    while (BaseObject* child = NextInList<BaseObject>(&walk)) {
        if (child->desc->flags & CLASS_FLAG_ANIMATION && !IsObjectInIdList(&self->sides[TRIGGER_SIDE_OFF].ids, child)
            && !IsObjectInIdList(&self->sides[TRIGGER_SIDE_ON].ids, child)) {
            AddTriggerClip(&self->sides[TRIGGER_SIDE_ON], child);
        }
    }
}

// Starts a trigger: finds the clips of both sides, and turns a persistent one that was on before a
// reload on again.
void StartTrigger(Trigger* self)
{
    self->mode = TRIGGER_MODE_UNSET;
    World* world = self->owner->world;
    for (s32 side = 0; side < TRIGGER_SIDE_COUNT; side++) {
        FindTriggerClips(world, &self->sides[side], self->owner);
    }
    if (self->persistent != 0 && TestFlagTableBit(&g_flagTable, self->flagIndex)) {
        AppendQueuedCall(world, (QueuedCallFn)RestoreTrigger, self, 0, 0);
    }
}

// Queued by StartTrigger: waits for TRIGGER_RESTORE_PASS, then turns the trigger on as restored.
void RestoreTrigger(Trigger* self, s32 pass)
{
    if (pass == 0) {
        AppendQueuedCall(self->owner->world, (QueuedCallFn)RestoreTrigger, self, TRIGGER_RESTORE_PASS, 0);
    } else {
        TurnTriggerOn(self, 1, 1);
    }
}

// Sets the on state (isOn) or off state of a walker the trigger drives (SetWalkerTarget).
void SetTriggerWalkerTarget(Trigger* self, s32 isOn, s32 id, s32 graphId, s32 state)
{
    SetWalkerTarget(self->walkerTargets, TRIGGER_WALKER_TARGET_CAPACITY, &self->walkerTargetCount, isOn, id, graphId, state);
}

// Changes a trigger's mode: going from off to on turns it on, and going from any mode but unset to off
// turns it off.
void SetTriggerMode(Trigger* self, s32 mode)
{
    s32 old = self->mode;
    if (mode == old) {
        return;
    }
    s32 turnsOn = old == TRIGGER_MODE_OFF && mode == TRIGGER_MODE_ON;
    s32 turnsOff = old != TRIGGER_MODE_UNSET && mode == TRIGGER_MODE_OFF;
    self->mode = mode;
    self->modeStartTime = g_gameClock.time;
    ResetRootRestFrames(self->owner);
    if (turnsOn != 0) {
        TurnTriggerOn(self, 0, 0);
    }
    if (turnsOff != 0) {
        TurnTriggerOff(self, 0);
    }
}

// Sets the on state (isOn) or off state of the walker with a graph id on the object with an id, in a
// table of walker targets, adding an entry for it if need be. Returns 0 when the table is full.
s32 SetWalkerTarget(WalkerTarget* table, s32 capacity, s32* count, s32 isOn, s32 id, s32 graphId, s32 state)
{
    for (s32 i = 0; i < *count; i++) {
        WalkerTarget* existing = &table[i];
        if (existing->id == id && (existing->graphId == OBJECT_ID_NONE || existing->graphId == graphId)) {
            if (isOn != 0) {
                existing->onState = state;
            } else {
                existing->offState = state;
            }
            return 1;
        }
    }
    // Bug: the last entry of the table is never used.
    if (*count + 1 >= capacity) {
        return 0;
    }
    s32 used = (*count)++;
    table[used].id = id;
    table[used].graphId = graphId;
    if (isOn != 0) {
        table[used].onState = state;
        table[used].offState = STATE_WALKER_KEY_NONE;
    } else {
        table[used].offState = state;
        table[used].onState = STATE_WALKER_KEY_NONE;
    }
    return 1;
}

// Sends the walkers of a table to their on states or off states.
void SendWalkersToTargets(World* self, s32 count, WalkerTarget* targets, BaseObject* context, s32 isOn)
{
    PlacedObject* found;
    for (s32 i = 0; i < count; i++) {
        WalkerTarget* target = &targets[i];
        if (GatherObjectsWithId(self,
                                OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                target->id, context, 1, &found) != 1) {
            // Bug: an entry whose object is not found, or has another of the same id just as near in the tree,
            // leaves out the entries after it too.
            return;
        }
        StateWalker* walker = FindObjectStateWalker(found, target->graphId);
        if (walker) {
            s32 state = isOn != 0 ? target->onState : target->offState;
            if (state != STATE_WALKER_KEY_NONE) {
                SetStateWalkerTarget(walker, state);
            }
        }
    }
}

// Does what one side of a trigger lists: plays its clips, each on the object it names, sends the
// walkers to their states and starts (on) or resets (off) the step sequence. A clip plays on from
// where it is, or, for a reversed trigger, from the end it plays away from; with seekToEnd one that
// holds at its end jumps there at once. A restored trigger leaves the step sequence alone.
void RunTriggerSide(Trigger* self, s32 side, s32 seekToEnd, s32 restored)
{
    s32 count = self->sides[side].clips.count;
    BaseObject** clips = self->sides[side].clips.values;
    for (s32 i = 0; i < count; i++) {
        Animation* clip = (Animation*)clips[i];
        BaseObject* target;
        s32 seek;
        if (MatchesObjectId(self->owner, clip->subjectId)) {
            target = self->owner;
        } else if (clip->subjectId != OBJECT_ID_NONE) {
            target = FindNearestObjectById(self->owner->world, clip->subjectId, self->owner);
        } else {
            target = NULL;
        }
        if (seekToEnd != 0 && clip->endMode == ANIM_END_HOLD) {
            seek = self->clipSpeed >= 0.0f ? ANIM_SEEK_FROM_END : ANIM_SEEK_ABSOLUTE;
            FindOrCreateSeekedAnimationPlayer(clip, target, seek, 0, 0.0f, self->clipSpeed);
        } else if (self->reversed != 0) {
            seek = self->clipSpeed < 0.0f ? ANIM_SEEK_FROM_END : ANIM_SEEK_ABSOLUTE;
            FindOrCreateSeekedAnimationPlayer(clip, target, seek, 0, 0.0f, self->clipSpeed);
        } else {
            FindOrCreateSeekedAnimationPlayer(clip, target, ANIM_SEEK_RELATIVE, 0, 0.0f, self->clipSpeed);
        }
    }
    SendWalkersToTargets(self->owner->world, self->walkerTargetCount, self->walkerTargets, self->owner,
                         side == TRIGGER_SIDE_ON);
    if (self->sequenceId != OBJECT_ID_NONE && restored == 0) {
        StepSequence* sequence = (StepSequence*)FindNearestObjectById(self->owner->world, self->sequenceId, self->owner);
        switch (side) {
        case TRIGGER_SIDE_OFF: ResetStepSequence(sequence); break;
        case TRIGGER_SIDE_ON: TriggerStepSequence(sequence); break;
        }
    }
}

// Turns a trigger on: tells the owner's script, plays the sound, runs the on side and goes to done
// unless the trigger stays on; a persistent one is remembered in the flag table. Restored after a
// reload, it plays no sound.
void TurnTriggerOn(Trigger* self, s32 seekToEnd, s32 restored)
{
    if (restored != 0) {
        TriggerScriptEvent(self->owner, SCRIPT_EVENT_RESTORED, 0, NULL);
    } else {
        TriggerScriptEvent(self->owner, SCRIPT_EVENT_ACTIVATED, 0, NULL);
    }
    if (self->silent == 0 && restored == 0) {
        StartSoundEffect(SOUND_EFFECT_TRIGGER_ON, NULL, self->owner, NULL, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE,
                         1.0f, 0.0f, 0.0f, NULL, NULL);
    }
    RunTriggerSide(self, TRIGGER_SIDE_ON, seekToEnd, restored);
    if (self->staysOn == 0) {
        SetTriggerMode(self, TRIGGER_MODE_DONE);
    }
    if (self->persistent != 0) {
        SetFlagTableBit(&g_flagTable, self->flagIndex);
    }
    self->owner->desc->sendNotification(self->owner, OBJECT_NOTIFY_TRIGGER_ON, self);
}

// Turns a trigger off: tells the owner's script and runs the off side.
void TurnTriggerOff(Trigger* self, s32 seekToEnd)
{
    TriggerScriptEvent(self->owner, SCRIPT_EVENT_DEACTIVATED, 0, NULL);
    RunTriggerSide(self, TRIGGER_SIDE_OFF, seekToEnd, 0);
    self->owner->desc->sendNotification(self->owner, OBJECT_NOTIFY_TRIGGER_OFF, self);
}

void InitSwitch(Switch* self)
{
    InitCollider(self);
    InitTrigger(&self->trigger);
}

void LoadSwitch(Switch* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    LoadTrigger(&self->trigger, self);
}

// Moves count items of an array to another place in it.
template <class T> static inline void MoveItems(T* dst, T* src, s32 count)
{
    MoveMemory(dst, src, count * sizeof(T));
}

// Adds a point marker's position to a slider's points: the marker of SWITCH_OFF_MARKER_ID goes
// first, as the off end, the others last.
void AddSwitchSlidePoint(Switch* self, BaseObject* marker, Vec4* position)
{
    s32 count = self->slidePointCount;
    s32 index;
    if (MatchesObjectId(marker, SWITCH_OFF_MARKER_ID)) {
        index = 0;
        if (count > 0) {
            // Bug: with two or more points already there, moves them up count places instead of one.
            MoveItems(&self->slidePoints[count], self->slidePoints, count);
        }
    } else {
        index = count;
    }
    self->slidePoints[index] = *position;
    self->slidePointCount++;
}

// Adds a rotation marker's rotation to a lever's rotations, in the same order.
void AddSwitchLeverRotation(Switch* self, BaseObject* marker, Mat3* rotation)
{
    s32 count = self->leverRotationCount;
    s32 index;
    if (MatchesObjectId(marker, SWITCH_OFF_MARKER_ID)) {
        index = 0;
        if (count > 0) {
            // Bug: with two or more rotations already there, moves them up count places instead of one.
            MoveItems(&self->leverRotations[count], &self->leverRotations[0], count);
        }
    } else {
        index = count;
    }
    self->leverRotations[index] = *rotation;
    self->leverRotationCount++;
}

// Returns the address of a matrix's row i.
static inline Vec4* RowOf(Mat3* matrix, s32 i)
{
    return &matrix->r[i];
}

// Holds a slider's points to its slide axis, and takes its limit normals along the line between the two ends.
static inline void SetSliderLimits(Switch* self)
{
    Vec4 offset;
    for (s32 i = 0; i < self->slidePointCount; i++) {
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(self->slidePoints[i]), Vu0::Q(self->pos));
        ConstrainColliderVector(self, &self->linearAnchor, &offset, &offset, NULL);
        Vu0::Q(self->slidePoints[i]) = Vu0::Add(Vu0::Q(self->pos), Vu0::Q(offset));
    }
    Vu0::Q(self->limitNormals[0]) = Vu0::Sub(Vu0::Q(self->slidePoints[self->slidePointCount - 1]),
                                             Vu0::Q(self->slidePoints[0]));
    Vu0::Q(self->limitNormals[0]) = Vu0::Normalize(Vu0::Q(self->limitNormals[0]));
    Vu0::Q(self->limitNormals[1]) = Vu0::MulX(Vu0::Q(self->limitNormals[0]), Vu0::Scalar(-1.0f));
}

// Starts a switch, off. A slider takes its points from its point markers, held to its slide axis,
// and its limit normals along the line between the two ends. A lever takes its rotations from its
// rotation markers, and its limit normals from the rows of its two end rotations across the hinge
// axis. Any hook among its children is kept.
void StartSwitch(Switch* self)
{
    ListWalk walk(&self->children);
    StartPlacedObject(self);
    StartTrigger(&self->trigger);
    SetSwitchMode(self, TRIGGER_MODE_OFF);
    s32 kind = self->kind;
    while (PlacedObject* child = NextInList<PlacedObject>(&walk)) {
        if (kind == SWITCH_KIND_SLIDER && IsObjectOfKind(child, CLASS_POINT_OBJECT)) {
            Vec4 point;
            TransformPointBetweenFrames(self, self->parent, &((TransformObject*)child)->pos, &point);
            AddSwitchSlidePoint(self, child, &point);
        } else if (kind == SWITCH_KIND_LEVER && IsObjectOfKind(child, CLASS_TRANSFORM_OBJECT)
                   && !IsObjectOfKind(child, CLASS_AIM_SPOT)) {
            Mat3 rotation;
            TransformRotationBetweenFrames(self, self->parent, &((TransformObject*)child)->rot, &rotation);
            AddSwitchLeverRotation(self, child, &rotation);
            child->desc->removeFromParent(child);
        }
        if (IsObjectOfKind(child, CLASS_HOOK_SPOT)) {
            self->hook = (HookSpot*)child;
        }
    }
    switch (kind) {
    case SWITCH_KIND_SLIDER:
        SetSliderLimits(self);
        break;
    case SWITCH_KIND_LEVER: {
        Vec4 between;
        Vec4 normals[2];
        Vec4 pivot;
        Vec4 firstTip;
        Vec4 lastTip;
        Vec4 axis;
        s32 lastIndex = self->leverRotationCount - 1;
        TransformDirectionBetweenFrames(self->parent, self, &self->angularAnchor.axis, &axis);
        Vec4* firstDirection;
        Vec4* lastDirection;
        const Vec4* testAxis;
        // By the hinge axis (X, Y or else Z), the rows of the first and last rotations that are the
        // limit normals and the directions the lever points in, and the unit axis of the test point.
        if (axis.x > SWITCH_AXIS_PICK) {
            normals[0] = self->leverRotations[0].r[2];
            firstDirection = &self->leverRotations[0].r[1];
            testAxis = &g_unitYVector;
            lastDirection = RowOf(&self->leverRotations[lastIndex], 1);
            normals[1] = self->leverRotations[lastIndex].r[2];
        } else if (axis.y > SWITCH_AXIS_PICK) {
            normals[0] = self->leverRotations[0].r[0];
            firstDirection = &self->leverRotations[0].r[2];
            testAxis = &g_unitZVector;
            lastDirection = RowOf(&self->leverRotations[lastIndex], 2);
            normals[1] = self->leverRotations[lastIndex].r[0];
        } else {
            normals[0] = self->leverRotations[0].r[1];
            firstDirection = &self->leverRotations[0].r[0];
            testAxis = &g_unitXVector;
            lastDirection = RowOf(&self->leverRotations[lastIndex], 0);
            normals[1] = self->leverRotations[lastIndex].r[1];
        }
        if (self->parent) {
            pivot = self->pos;
        } else {
            pivot = self->worldPos;
        }
        CopyMemory(self->limitNormals, normals, sizeof(normals));
        Vu0::Q(self->testPoint) = Vu0::MulX(Vu0::Q(*testAxis), Vu0::Scalar(SWITCH_TIP_LENGTH));
        Vu0::Q(firstTip) = Vu0::MulAddX(Vu0::Q(pivot), Vu0::Q(*firstDirection), Vu0::Scalar(SWITCH_TIP_LENGTH));
        Vu0::Q(lastTip) = Vu0::MulAddX(Vu0::Q(pivot), Vu0::Q(*lastDirection), Vu0::Scalar(SWITCH_TIP_LENGTH));

        // Turn around the limit normal that faces away from the other limit, so that both face the range between them.
        Vu0::Q(between) = Vu0::Sub(Vu0::Q(lastTip), Vu0::Q(firstTip));
        if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->limitNormals[1]), Vu0::Q(between))) > 0.0f) {
            Vu0::Q(self->limitNormals[1]) = Vu0::MulX(Vu0::Q(self->limitNormals[1]), Vu0::Scalar(-1.0f));
        } else {
            Vu0::Q(self->limitNormals[0]) = Vu0::MulX(Vu0::Q(self->limitNormals[0]), Vu0::Scalar(-1.0f));
        }
        break;
    }
    case SWITCH_KIND_PRESSURE_PLATE:
        break;
    }
}

// Copies a switch; the copy's trigger keeps its own flag-table index and belongs to the copy.
void CopySwitch(Switch* self, Switch* src)
{
    s32 ownFlagIndex = self->trigger.flagIndex;
    CopyCollider(self, src);
    self->trigger.flagIndex = ownFlagIndex;
    self->trigger.owner = self;
}

void SetSwitchMode(Switch* self, s32 mode)
{
    SetTriggerMode(&self->trigger, mode);
}

// Whether an object may press a pressure plate, by its id and then by its class. A list of what
// counts, when it has entries, takes the place of the list of what does not.
s32 PassesSwitchFilters(Switch* self, BaseObject* object)
{
    if (self->includedIdCount > 0) {
        s32 i;
        for (i = 0; i < self->includedIdCount; i++) {
            if (MatchesObjectId(object, self->includedIds[i]) != 0) {
                break;
            }
        }
        if (i >= self->includedIdCount) {
            return 0;
        }
    } else if (self->excludedIdCount > 0) {
        s32 i;
        for (i = 0; i < self->excludedIdCount; i++) {
            if (MatchesObjectId(object, self->excludedIds[i]) != 0) {
                break;
            }
        }
        if (i < self->excludedIdCount) {
            return 0;
        }
    }
    if (self->includedKindCount > 0) {
        s32 i;
        for (i = 0; i < self->includedKindCount; i++) {
            if (IsObjectOfKind(object, self->includedKinds[i])) {
                break;
            }
        }
        if (i >= self->includedKindCount) {
            return 0;
        }
    } else if (self->excludedKindCount > 0) {
        s32 i;
        for (i = 0; i < self->excludedKindCount; i++) {
            if (IsObjectOfKind(object, self->excludedKinds[i])) {
                break;
            }
        }
        if (i < self->excludedKindCount) {
            return 0;
        }
    }
    return 1;
}

// The distance FindNearestSwitchSlidePoint starts from (its x), farther than any point.
extern const Vec4 g_slidePointStartDistance = { F32_MAX, 0.0f, 0.0f, 0.0f };

// Returns the index of the slider's point nearest its position, or 0 when it has no points. Stores the distance to
// it when distance is not null.
s32 FindNearestSwitchSlidePoint(Switch* self, f32* distance)
{
    f32 best = g_slidePointStartDistance.x;
    s32 nearest;
    if (self->slidePointCount == 0) {
        return 0;
    }
    for (s32 i = self->slidePointCount - 1; i >= 0; i--) {
        f32 dist = Vu0::Distance(self->slidePoints[i], self->pos);
        bool closer = dist < best;
        if (closer) {
            best = dist;
            nearest = i;
        }
    }
    if (distance) {
        *distance = best;
    }
    return nearest;
}

// Returns the index of the lever's rotation nearest its own, or 0 when it has no rotations. Stores the angle between
// them when angle is not null.
// Bug: a lever turned 90 degrees or more from every one of them gets an index that was never set.
s32 FindNearestSwitchLeverRotation(Switch* self, f32* angle)
{
    Mat3 product;
    f32 bestCosine = 0.0f;
    s32 bestIndex;

    if (self->leverRotationCount == 0) {
        return 0;
    }
    for (s32 i = self->leverRotationCount - 1; i >= 0; i--) {
        ComputeTurnBetweenRotations(&self->rot, &self->leverRotations[i], &product);
        f32 cosine = GetMatrixRotationCosine(&product);
        if (bestCosine < cosine) {
            bestCosine = cosine;
            bestIndex = i;
        }
    }
    if (angle) {
        *angle = Arccosine(bestCosine);
    }
    return bestIndex;
}

// Steps a switch: a slider or lever springs toward the end it is nearest, or toward the off end while
// it resets.
void StepSwitch(Switch* self, f32 dt)
{
    StepCollider(self, dt);
    switch (self->kind) {
    case SWITCH_KIND_SLIDER:
        if (self->slidePointCount != 0) {
            Vec4* target = self->slidePoints;
            if (self->trigger.mode != TRIGGER_MODE_RESETTING) {
                target += self->targetIndex;
            }
            SteerColliderTowardPosition(self, target, self->positionSpring->gains, &g_zeroVector,
                                        self->velocitySpring->gains, dt);
        }
        break;
    case SWITCH_KIND_LEVER:
        if (self->leverRotationCount != 0) {
            Mat3* target = self->leverRotations;
            if (self->trigger.mode != TRIGGER_MODE_RESETTING) {
                target += self->targetIndex;
            }
            SteerColliderTowardRotation(self, target, self->rotationSpring->gains, &g_zeroVector,
                                        self->spinSpring->gains, dt);
        }
        break;
    }
}

// Stops a slider or lever at its two ends: past a limit plane by more than SWITCH_WALL_SLACK, it is
// given a contact with no bounce along that limit's normal. A slider is measured by its position
// against planes through its first two points, a lever by its test point against planes through its hinge.
// Replaces the contacts made the last time.
void RebuildSwitchLimitContacts(Switch* self)
{
    Vec4 limitPoints[2];
    Vec4 limitNormals[2];
    Vec4 testPos;
    Vec4* where;
    f32 firstAlong;         // where the switch is along each limit's normal ...
    f32 secondAlong;
    f32 firstLimit;         // ... and where the limit is
    f32 secondLimit;

    if (self->slidePointCount == 0 && self->leverRotationCount == 0) {
        return;
    }
    if (self->extraContacts) {
        FreePooledContactChain(self->world, self->extraContacts);
        self->extraContacts = NULL;
    }
    for (s32 i = 0; i < 2; i++) {
        if (i < self->slidePointCount) {
            TransformPointBetweenFrames(self->parent, NULL, &self->slidePoints[i], &limitPoints[i]);
        }
        TransformDirectionBetweenFrames(self->parent, NULL, &self->limitNormals[i], &limitNormals[i]);
    }
    if (self->kind == SWITCH_KIND_SLIDER) {
        // The two normals are opposite.
        where = &self->worldPos;
        firstAlong = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(self->worldPos), Vu0::Q(limitNormals[0])));
        firstLimit = Vu0::ToFloat(Vu0::Dot(Vu0::Q(limitPoints[0]), Vu0::Q(limitNormals[0])));
        secondLimit = Vu0::ToFloat(Vu0::Dot(Vu0::Q(limitPoints[1]), Vu0::Q(limitNormals[1])));
        secondAlong = -firstAlong;
    } else {
        TransformPointBetweenFrames(self, NULL, &self->testPoint, &testPos);
        where = &testPos;
        firstLimit = Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->worldPos), Vu0::Q(limitNormals[0])));
        secondLimit = Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->worldPos), Vu0::Q(limitNormals[1])));
        firstAlong = Vu0::ToFloat(Vu0::Dot(Vu0::Q(testPos), Vu0::Q(limitNormals[0])));
        secondAlong = Vu0::ToFloat(Vu0::Dot(Vu0::Q(testPos), Vu0::Q(limitNormals[1])));
    }
    f32 firstGap = firstAlong - firstLimit;
    if (firstGap < -SWITCH_WALL_SLACK) {
        BodyContact* contact = CreatePooledContact(self, NULL, where, &limitNormals[0], firstGap,
                                                   CONTACT_KIND_ONE_SIDED, NULL, NULL, &self->extraContacts);
        contact->bounce = 0.0f;
    } else {
        f32 secondGap = secondAlong - secondLimit;
        if (secondGap < -SWITCH_WALL_SLACK) {
            BodyContact* contact = CreatePooledContact(self, NULL, where, &limitNormals[1], secondGap,
                                                       CONTACT_KIND_ONE_SIDED, NULL, NULL, &self->extraContacts);
            contact->bounce = 0.0f;
        }
    }
}

// Resets a done switch after its duration, counted from when Sly lets go of its hook.
static inline void ResetDoneSwitch(Switch* self)
{
    Player* player = g_player;
    if (player && player->state == PLAYER_STATE_SWING && player->swingHook == self->hook) {
        self->trigger.modeStartTime = g_gameClock.time;
    }
    f32 duration = self->trigger.duration;
    if (duration >= 0.0f && duration < g_gameClock.time - self->trigger.modeStartTime) {
        SetSwitchMode(self, TRIGGER_MODE_RESETTING);
    }
}

// Ends the reset of a switch. A slider or lever that has reached the off end, a plate and a hook go back to on, without
// turning on again, and ChooseSwitchMode takes them from there to off; a struck one goes straight to off.
static inline void FinishSwitchReset(Switch* self)
{
    s32 nextMode = TRIGGER_MODE_UNSET;
    switch (self->kind) {
    case SWITCH_KIND_SLIDER:
        if (!FindNearestSwitchSlidePoint(self, NULL)) {
            nextMode = TRIGGER_MODE_ON;
        }
        break;
    case SWITCH_KIND_LEVER:
        if (!FindNearestSwitchLeverRotation(self, NULL)) {
            nextMode = TRIGGER_MODE_ON;
        }
        break;
    case SWITCH_KIND_PRESSURE_PLATE:
    case SWITCH_KIND_HOOK:
        nextMode = TRIGGER_MODE_ON;
        break;
    case SWITCH_KIND_STRUCK:
        nextMode = TRIGGER_MODE_OFF;
        break;
    }
    if (nextMode != TRIGGER_MODE_UNSET) {
        SetSwitchMode(self, nextMode);
    }
}

// Turns a switch on or off by its kind and where it stands. A struck one stays as it is.
static inline void ChooseSwitchMode(Switch* self)
{
    s32 nextMode = self->trigger.mode;
    s32 kind = self->kind;
    switch (kind) {
    case SWITCH_KIND_STRUCK:
        break;
    case SWITCH_KIND_HOOK: {
        Player* player = g_player;
        nextMode = TRIGGER_MODE_OFF;
        if (player && player->state == PLAYER_STATE_SWING && player->swingHook == self->hook) {
            nextMode = TRIGGER_MODE_ON;
        }
        break;
    }
    case SWITCH_KIND_PRESSURE_PLATE: {
        Collider* root = self->body();
        nextMode = TRIGGER_MODE_OFF;
        for (ContactRow* row = root->contacts->head; row; row = row->next) {
            for (BodyContact* contact = row->head; contact; contact = contact->next) {
                s32 side = GetContactEndOf(contact, root);
                if (contact->end[side].part == self && PassesSwitchFilters(self, contact->end[1 - side].body)) {
                    nextMode = TRIGGER_MODE_ON;
                    goto setMode;
                }
            }
        }
        break;
    }
    default: {
        // A slider or lever switches when it reaches the other end.
        // Bug: without points or rotations the distance is never set, so one a script turned on may turn off again.
        s32 index;
        s32 close;
        s32 mode = self->trigger.mode;
        nextMode = mode;
        if (kind == SWITCH_KIND_SLIDER) {
            f32 distance;
            index = FindNearestSwitchSlidePoint(self, &distance);
            close = distance < SWITCH_POINT_NEAR;
        } else {
            f32 angle;
            index = FindNearestSwitchLeverRotation(self, &angle);
            close = angle < SWITCH_ANGLE_NEAR;
        }
        if (close) {
            if (index == 0 && mode == TRIGGER_MODE_ON) {
                nextMode = TRIGGER_MODE_OFF;
            } else if (index == 1 && mode == TRIGGER_MODE_OFF) {
                nextMode = TRIGGER_MODE_ON;
            }
        }
        if (self->targetIndex != index) {
            ResetRootRestFrames(self);
            self->targetIndex = index;
        }
        break;
    }
    }
setMode:
    SetSwitchMode(self, nextMode);
}

// Updates a switch: chooses its mode by its kind and where it stands. A done one resets after its
// duration, counted from when Sly lets go of its hook. A resetting one goes back to on, a slider or
// lever once it reaches the off end, without turning on again, and from there to off; a struck one
// goes straight to off.
void UpdateSwitch(Switch* self, f32 dt)
{
    UpdateCollider(self, dt);
    switch (self->trigger.mode) {
    case TRIGGER_MODE_DONE:
        ResetDoneSwitch(self);
        break;
    case TRIGGER_MODE_FROZEN:
        break;
    case TRIGGER_MODE_RESETTING:
        FinishSwitchReset(self);
        break;
    case TRIGGER_MODE_OFF:
    case TRIGGER_MODE_ON:
        ChooseSwitchMode(self);
        break;
    }
}

// Handles an attack on a switch, which turns a struck switch on.
s32 HandleSwitchObjectEvent(Switch* self, ObjectEvent* ev)
{
    s32 handled = HandleColliderObjectEvent(self, ev);
    if (handled != 0 && (ev->eventFlags & OBJECT_EVENT_FLAG_ABSORB) == 0 && self->kind == SWITCH_KIND_STRUCK
        && self->trigger.mode == TRIGGER_MODE_OFF) {
        SetSwitchMode(self, TRIGGER_MODE_ON);
    }
    return handled;
}

// Sets a trigger volume up: it stays where it is and nothing touches it.
void InitTriggerVolume(TriggerVolume* self)
{
    InitCollider(self);
    InitTrigger(&self->trigger);
    self->partUntouchable = 1;
    SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
}

// Loads a trigger volume; one that reports what is inside stays on while something is.
void LoadTriggerVolume(TriggerVolume* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    LoadTrigger(&self->trigger, self);
    if (self->reportsInside != 0) {
        self->trigger.staysOn = 1;
    }
}

// Starts a trigger volume, off, and finds the objects it watches; it watches what the player controls when it lists none.
void StartTriggerVolume(TriggerVolume* self)
{
    StartPlacedObject(self);
    StartTrigger(&self->trigger);
    SetTriggerVolumeMode(self, TRIGGER_MODE_OFF);
    for (s32 i = 0; i < self->watchedIdCount; i++) {
        PlacedObject* object = (PlacedObject*)FindNearestObjectById(self->world, self->watchedIds[i], self);
        if (object) {
            self->watchedObjects[self->watchedObjectCount++] = object;
        }
    }
    if (self->watchedIdCount == 0) {
        self->watchesPlayer = 1;
    }
}

// Copies a trigger volume; the copy's trigger keeps its own flag-table index and belongs to the
// copy.
void CopyTriggerVolume(TriggerVolume* self, TriggerVolume* src)
{
    s32 ownFlagIndex = self->trigger.flagIndex;
    CopyCollider(self, src);
    self->trigger.flagIndex = ownFlagIndex;
    self->trigger.owner = self;
}

void SetTriggerVolumeMode(TriggerVolume* self, s32 mode)
{
    SetTriggerMode(&self->trigger, mode);
}

// Finds where an object is in the world. Leaves pos as it is for an object of any other class.
static inline void LocateWatchedObject(PlacedObject* object, Vec4* pos)
{
    if (object->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
        *pos = object->worldPos;
    } else if (IsObjectOfKind(object, CLASS_CAMERA)) {
        *pos = ((TransformObject*)object)->pos;
    } else if (IsObjectOfKind(object, CLASS_POINT_OBJECT)) {
        ConvertPositionToWorld(object, pos);
    } else if (IsObjectOfKind(object, CLASS_TRANSFORM_OBJECT)) {
        GetObjectWorldPosition(object, pos);
    }
}

// Whether a point is inside the volume's sphere or its face tree.
static inline bool IsInsideTriggerVolume(TriggerVolume* self, Vec4* pos)
{
    return (self->isSphere && Vu0::Distance(*pos, self->worldPos) < self->sphereRadius)
        || (self->tree.nodes && FindFaceTreeNodeForPoint(pos, self->tree.nodes) != 0);
}

// Updates a trigger volume: it is on while an object it watches is inside its sphere or its face
// tree. A done one goes back to on or off after its duration. One that reports what is inside keeps
// the objects and raises a script event when they change.
void UpdateTriggerVolume(TriggerVolume* self, f32 dt)
{
    PlacedObject* found[TRIGGER_VOLUME_OBJECT_CAPACITY];
    PlacedObject* candidate;
    UpdateCollider(self, dt);
    switch (self->trigger.mode) {
    case TRIGGER_MODE_DONE:
        if (self->trigger.duration >= 0.0f && self->trigger.duration < g_gameClock.time - self->trigger.modeStartTime) {
            if (self->turnsOnAgain != 0) {
                SetTriggerVolumeMode(self, TRIGGER_MODE_ON);
            } else {
                SetTriggerVolumeMode(self, TRIGGER_MODE_OFF);
            }
        }
        return;
    case TRIGGER_MODE_OFF:
    case TRIGGER_MODE_ON:
        break;
    case TRIGGER_MODE_FROZEN:
    default:
        return;
    }
    s32 foundCount = 0;
    s32 anyInside = 0;
    if (self->watchesPlayer != 0) {
        candidate = GetActiveControllable();
        if (candidate) {
            self->watchedObjects[0] = candidate;
            self->watchedObjectCount = 1;
        } else {
            self->watchedObjectCount = 0;
        }
    }
    for (s32 i = 0; i < self->watchedObjectCount; i++) {
        candidate = self->watchedObjects[i];
        Vec4 pos;
        LocateWatchedObject(candidate, &pos);
        if (IsInsideTriggerVolume(self, &pos)) {
            anyInside = 1;
            if (self->reportsInside == 0) {
                break;
            }
            if (IsObjectAttached(candidate)) {
                found[foundCount++] = candidate;
            }
        }
    }
    if (self->reportsInside != 0) {
        s32 changed = 0;
        if (self->insideCount != foundCount) {
            changed = 1;
        } else {
            for (s32 i = 0; i < foundCount; i++) {
                if (found[i] != self->inside[i]) {
                    changed = 1;
                    break;
                }
            }
        }
        if (changed) {
            self->insideCount = foundCount;
            CopyMemory(self->inside, found, foundCount * sizeof(found[0]));
            TriggerScriptEvent(self, SCRIPT_EVENT_INSIDE_CHANGED, 0, NULL);
        }
    }
    SetTriggerVolumeMode(self, anyInside ? TRIGGER_MODE_ON : TRIGGER_MODE_OFF);
}

// Lists the objects inside a trigger volume for a script. Returns 0 when the list takes no more.
s32 ListTriggerVolumeInside(TriggerVolume* self, ScriptListBuilder* builder)
{
    for (s32 i = 0; i < self->insideCount; i++) {
        if (AppendValueToScriptList(builder, &self->inside[i]) == 0) {
            return 0;
        }
    }
    return 1;
}

// The property setters that add the id of a clip to what a trigger plays on turning on or off. The owner is not used.
void AddTriggerOnClipId(Trigger* trigger, Collider* owner, s32 id)
{
    AddTriggerClipId(&trigger->sides[TRIGGER_SIDE_ON].ids, id);
}

void AddSwitchOnClipId(Switch* self, s32 id)
{
    AddTriggerOnClipId(&self->trigger, self, id);
}

void AddTriggerVolumeOnClipId(TriggerVolume* self, s32 id)
{
    AddTriggerOnClipId(&self->trigger, self, id);
}

void AddTriggerOffClipId(Trigger* trigger, Collider* owner, s32 id)
{
    AddTriggerClipId(&trigger->sides[TRIGGER_SIDE_OFF].ids, id);
}

void AddSwitchOffClipId(Switch* self, s32 id)
{
    AddTriggerOffClipId(&self->trigger, self, id);
}

void AddTriggerVolumeOffClipId(TriggerVolume* self, s32 id)
{
    AddTriggerOffClipId(&self->trigger, self, id);
}

// The property setters of a pressure plate's filters (PassesSwitchFilters).
void AddSwitchIncludedId(Switch* self, s32 id)
{
    self->includedIds[self->includedIdCount++] = id;
}

void AddSwitchExcludedId(Switch* self, s32 id)
{
    self->excludedIds[self->excludedIdCount++] = id;
}

void AddSwitchIncludedKind(Switch* self, s32 kind)
{
    self->includedKinds[self->includedKindCount++] = kind;
}

void AddSwitchExcludedKind(Switch* self, s32 kind)
{
    self->excludedKinds[self->excludedKindCount++] = kind;
}

// Adds an object to the ones a trigger volume watches.
void AddTriggerVolumeWatchedId(TriggerVolume* self, s32 id)
{
    self->watchedIds[self->watchedIdCount++] = id;
}

// The setters, for scripts and level data, of a walker the switch or trigger volume drives
// (SetTriggerWalkerTarget).
void SetSwitchWalkerTarget(Switch* self, s32 isOn, s32 id, s32 graphId, s32 state)
{
    SetTriggerWalkerTarget(&self->trigger, isOn, id, graphId, state);
}

void SetTriggerVolumeWalkerTarget(TriggerVolume* self, s32 isOn, s32 id, s32 graphId, s32 state)
{
    SetTriggerWalkerTarget(&self->trigger, isOn, id, graphId, state);
}
