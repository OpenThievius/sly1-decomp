// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "game_clock.h"
#include "hit_kind.h"
#include "object_event.h"
#include "player_state.h"
#include "game_progress.h"
#include "asm_func.h"
#include "list_walk.h"
#include "scaled_transform.h"
#include "functions/anim_record.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/path_follower.h"
#include "functions/player.h"
#include "functions/pooled_object.h"
#include "functions/sound_system.h"
#include "functions/switched_collider.h"
#include "functions/timed_object.h"
#include "functions/world.h"
#include "functions/collider_span.h"
#include "functions/warp_menu.h"
#include "functions/effect_spawner.h"
#include "functions/placed_object.h"
#include "list_iter.h"
#include "timed_object.h"
#include "switched_collider.h"
#include "world.h"
#include "globals.h"
#include "object_link.h"
#include "state_trigger.h"
#include "hit_request.h"
#include "vu0.h"
#include "path_curve.h"

// The classes of a timed group's children PostLoadTimedGroup sorts out.
#define TIMED_CLASS_EFFECT_SPAWNER 0x50 // effect_spawner.h
#define TIMED_CLASS_PATH_CURVE 0x6E     // path_curve_object.h

// The script event a timed object sends when it trips (armed to tripped).
#define TIMED_EVENT_TRIPPED 2

// The effect spawner of this id is pinned to a beam's cut only by objects carrying
// COLLIDER_FLAG_PINS_BEAM_SPARKS; the others by anything [inference].
#define TIMED_GROUP_FLAGGED_SPAWNER_ID 0x289
#define COLLIDER_FLAG_PINS_BEAM_SPARKS (1ULL << 56) // [inference]

// A timed group looks along its beams once per step of 1/30 s, the groups staggered over it.
#define TIMED_GROUP_STEP_TIME (1.0f / 30.0f)

// The sounds the objects start (StartSoundEffect ids).
#define TIMED_SOUND_GROUP_HUM 0x1A
#define TIMED_SOUND_SEQUENCED_BEAM 0x1B
#define TIMED_SOUND_BLINK_ARMED 15
#define TIMED_SOUND_BLINK_REPEAT_ARMED 27

// A trigger that fired less than this long before an end request keeps the object off.
#define TIMED_TRIGGER_HOLD_TIME 0.2f

// The world's keyed object that draws beams when an object names none of its own.
#define TIMED_KEYED_BEAM_OBJECT 11

// SetColliderAnchors' mode for an anchor that allows no motion (collider.cpp's ANCHOR_LOCKED).
#define TIMED_ANCHOR_LOCKED 3

// A sequenced object's thinnest cross-section (its scale) and the width of its beam.
#define SEQUENCED_THINNEST 0.1f
#define SEQUENCED_BEAM_WIDTH 10.0f

// FrameRange::mode: how a blink object's frame range is stepped through.
#define FRAME_RANGE_LOOP 0
#define FRAME_RANGE_PING_PONG 1

// The record at PlacedObject::aimAttachment of these objects (an AimAttachment): its near key is
// cleared at start, set to 4 as the shrink begins and cleared again as the object grows back.
struct TimedAimRecord {
    u8 pad0[0x44];
    s32 nearKey;            // 0x44: AimAttachment::nearKey
};

// The curve object at 0x34 of a path curve object.
struct GroupCurveObject {
    u8 pad00[0x34];
    PathCurve* curve;       // 0x34
};

struct DrawPoints {
    u8 pad0[0xC];
    s32 count;
    u8 pad10[0x18 - 0x10];
    Vec4* points;
};

struct SequencedTransform {
    Quad16 rows[4];
    f32 outerFade;
    f32 innerFade;
    u8 pad48[8];
};

ObjectLink g_timedGroupLinks[2] = { { 2, 0x28A, 0xAE4 }, { 2, 0x28B, 0xAE8 } };

s32 g_groupStaggerDirty = 0;

ObjectLink g_sequencedObjectLinks[2] = {
    { 2, 0x28C, 0x5D0 },
    { 2, 0x28D, 0x5D4 },
};

// Initialiser of the timed object: a collider that does not repeat, with no state yet.
void InitTimedObject(TimedObject* self)
{
    InitCollider(self);
    self->repeating = 0;
    self->state = TIMED_STATE_NONE;
}

// Slot 76: sets the state trigger the timed object resets when it trips.
void SetTimedObjectTarget(TimedObject* self, void* trigger)
{
    self->trigger = (StateTrigger*)trigger;
}

// Slot 77 of class 0x30, the end of every subclass's: sets the state and the time it was
// entered. Tripping (armed to tripped) first resets the trigger, which may send the object back
// to another state (kept), and sends the object's script the tripped event.
void EnterTimedObjectState(TimedObject* self, s32 state)
{
    if (self->state == state) return;
    if (self->state == TIMED_STATE_ARMED && state == TIMED_STATE_TRIPPED) {
        if (self->trigger != 0) {
            SetStateTriggerStateFromMessage(self->trigger, 0);
            if (self->state != TIMED_STATE_ARMED) state = self->state;
        }
        TriggerScriptEvent(self, TIMED_EVENT_TRIPPED, 0, 0);
    }
    self->state = state;
    self->stateStartTime = g_gameClock.time;
}

// Whether a timed object reacts to an object: always when it accepts everything, otherwise when
// the object is not excluded and matches one of the accepted ids or accepted classes.
s32 IsObjectInAcceptLists(TimedObject* self, void* object)
{
    if (self->acceptsAll != 0) {
        return 1;
    }
    if (IsObjectExcluded(self, object) != 0) {
        return 0;
    }
    for (s32 i = 0; i < self->acceptedObjectIds.count; i++) {
        if (MatchesObjectId((BaseObject*)object, self->acceptedObjectIds.items[i]) != 0) {
            return 1;
        }
    }
    for (s32 i = 0; i < self->acceptedClassIds.count; i++) {
        if (IsObjectOfKind((BaseObject*)object, self->acceptedClassIds.items[i]) != 0) {
            return 1;
        }
    }
    return 0;
}

// Whether an object matches one of the timed object's excluded ids or excluded classes.
s32 IsObjectExcluded(TimedObject* self, void* object)
{
    for (s32 i = 0; i < self->excludedObjectIds.count; i++) {
        if (MatchesObjectId((BaseObject*)object, self->excludedObjectIds.items[i]) != 0) {
            return 1;
        }
    }
    for (s32 i = 0; i < self->excludedClassIds.count; i++) {
        if (IsObjectOfKind((BaseObject*)object, self->excludedClassIds.items[i]) != 0) {
            return 1;
        }
    }
    return 0;
}

// Whether an object is the only thing the timed object accepts: exactly one accepted id, no
// accepted classes, no accept-all, and the object matches it (a timed group asks this of the
// player, to test its beams against him alone).
s32 IsSoleAcceptedObject(TimedObject* self, void* object)
{
    // one condition with the call last, as retail tests it (early returns or a returned
    // condition give the frame a saved register)
    if (object == 0) return 0;
    if (self->acceptsAll == 0 && self->acceptedObjectIds.count == 1 && self->acceptedClassIds.count == 0
        && MatchesObjectId((BaseObject*)object, self->acceptedObjectIds.items[0]) != 0) {
        return 1;
    }
    return 0;
}

// Run when the object has hurt the player: stops the track the object rides (if it has one),
// keeping its speed so that UpdateTimedObject can give it back once the player recovers.
void StopTrackPlayer(TimedObject* self)
{
    TrackPlayer* track = (TrackPlayer*)FindTrackPlayer(self);

    if (track != 0) {
        self->heldValue = track->speed.f;
        track->speed.w = 0;
        self->heldTrack = track;
    }
}

// Per-frame update of a timed object: the collider's, and once the player is no longer hurt the
// track it stopped (StopTrackPlayer) gets its speed back.
void UpdateTimedObject(TimedObject* self, f32 dt)
{
    UpdateCollider(self, dt);
    TrackPlayer* track = self->heldTrack;
    if (track != 0) {
        Player* player = g_player;
        if (player != 0) {
            if (player->state != PLAYER_STATE_HURT) {
                track->speed.f = self->heldValue;
                self->heldTrack = 0;
                self->heldValue = 0.0f;
            }
        }
    }
}

// Adds an id to one of the timed object's four-entry id lists (ignored when full).
static inline void AddToIdList(ObjectIdList* list, s32 id)
{
    u32 count = list->count;
    if (count < sizeof(list->items) / sizeof(list->items[0])) {
        list->items[count] = id;
        list->count = count + 1;
    }
}

// Adds an object id the timed object accepts.
void AddTimedObjectAcceptedObjectId(TimedObject* self, s32 id)
{
    AddToIdList(&self->acceptedObjectIds, id);
}

// Adds an object id the timed object ignores.
void AddTimedObjectExcludedObjectId(TimedObject* self, s32 id)
{
    AddToIdList(&self->excludedObjectIds, id);
}

// Adds a class the timed object accepts.
void AddTimedObjectAcceptedClassId(TimedObject* self, s32 classId)
{
    AddToIdList(&self->acceptedClassIds, classId);
}

// Adds a class the timed object ignores.
void AddTimedObjectExcludedClassId(TimedObject* self, u32 classId)
{
    AddToIdList(&self->excludedClassIds, classId);
}

// Initialiser of the timed group: the timed object's, at fade 1.
void InitTimedGroup(TimedGroup* self)
{
    InitTimedObject(self);
    self->fade = 1.0f;
}

// Loads a timed group's collider from the stream and resolves its two links.
void LoadTimedGroup(TimedGroup* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, 2, g_timedGroupLinks);
}

// A walk of a list that RemoveFromList keeps valid: the frame is pushed on g_activeListFrames
// (list_iter.h) and each step reads the next item through the link.
template <class T> struct NextInList {
    static T* Of(ListFrame* it)
    {
        T* obj = *(T**)it->link;
        it->link = (u8*)obj + it->offset;
        return obj;
    }
};

// Slot 15 of class 0x31, after loading: sorts the group's children. Each path curve of kind 0
// becomes a beam (the group's child groups, up to 16), its length the beam's full length; each
// effect spawner becomes an entry of the first beam (up to four), stopped until a beam is cut.
// The group's reach then widens to cover every beam point, and its parents' to cover it.
void PostLoadTimedGroup(TimedGroup* self)
{
    ListFrame frame;
    Vec4 point;
    PostLoadPlacedObject(self);
    BeginListWalk::Of(&frame, &self->children);
    BaseObject* child;
    while ((child = NextInList<BaseObject>::Of(&frame)) != 0) {
        if (IsObjectOfKind(child, TIMED_CLASS_PATH_CURVE) != 0) {
            if ((u32)self->groupCount < sizeof(self->groups) / sizeof(self->groups[0])) {
                PathCurve* curve = ((GroupCurveObject*)child)->curve;
                if (curve->kind == 0) {
                    s32 index = self->groupCount;
                    self->groupCount = index + 1;
                    // a field access here changes retail's code: groups[index] is addressed from self with the index scaled
                    TimedGroupChild* beam = (TimedGroupChild*)((u8*)self + index * 0x50 + 0x5E0);
                    beam->child = child;
                    beam->riseScale = curve->lengths[curve->count - 1];
                    // The point buffers of DrawTimedGroup and ChooseTimedGroupState hold the
                    // longest curve (a max through a pointer, read and written once as retail
                    // does; a plain if on the field changes the code)
                    s32* widest = &self->widestCurveCount;
                    s32 widestCount = *widest;
                    if (!(curve->count < widestCount)) {
                        widestCount = curve->count;
                    }
                    *widest = widestCount;
                    for (s32 i = 0; i < curve->count; i++) {
                        TransformPointBetweenFrames(self, 0, &((Vec4*)curve->points)[i], &point);
                        f32 distance = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(point))));
                        if (self->boundRadius < distance) {
                            self->boundRadius = distance;
                        }
                    }
                }
            }
        } else if (IsObjectOfKind(child, TIMED_CLASS_EFFECT_SPAWNER) != 0) {
            if ((u32)self->groups[0].count < 4) {
                TimedGroupEntry* entry = &self->groups[0].items[self->groups[0].count++];
                entry->obj = child;
                entry->value = child->id == TIMED_GROUP_FLAGGED_SPAWNER_ID;
                StopEffectSpawner((EffectSpawner*)child);
            }
        }
    }
    // The wider reach changes the visibility mask, here and up through the parents (those whose
    // mask is not asked for every frame: visibilityMaskMode 2)
    if (self->visibilityMaskMode != 2) {
        QueryValueListMask((ValueListObject*)self->world->valueListObject, self->boundRadius, (u128*)&self->worldPos, &self->visibilityMask);
    }
    PlacedObject* object = self;
    if (object->parent != 0) {
        do {
            f32 reach = Vu0::ToFloat(Vu0::Length(Vu0::Q(object->pos))) + object->boundRadius;
            PlacedObject* parent = (PlacedObject*)object->parent;
            if (reach <= parent->boundRadius) {
                break;
            }
            parent->boundRadius = reach;
            if (parent->visibilityMaskMode != 2) {
                QueryValueListMask((ValueListObject*)parent->world->valueListObject, reach, (u128*)&parent->worldPos, &parent->visibilityMask);
            }
            object = (PlacedObject*)object->parent;
        } while (object->parent != 0);
    }
    g_activeListFrames = frame.prev;
}

// Slot 16 of class 0x31, at start: takes each beam's path curve out of the children and gives
// every beam but the first its own copies of the first beam's effect spawners (created, loaded
// and started like the originals). Then records whether the group looks for the player alone and
// enters the initial state.
void CloneTimedGroupEntries(TimedGroup* self)
{
    TimedGroupChild* first = &self->groups[0];
    StartPlacedObject(self);
    for (s32 i = 0; i < self->groupCount; i++) {
        TimedGroupChild* beam = &self->groups[i];
        BaseObject* curveObject = beam->child;
        curveObject->desc->removeFromParent(curveObject);
        if (i != 0) {
            for (s32 j = 0; j < first->count; j++) {
                TimedGroupEntry* original = first->items + j;
                TimedGroupEntry* copy = beam->items + j;
                BaseObject* spawner = (BaseObject*)CreateObjectCopy(original->obj, self->world, self);
                copy->obj = spawner;
                if (spawner->desc->postLoad != 0) {
                    spawner->desc->postLoad(spawner);
                }
                spawner = copy->obj;    // read back from the entry, as retail does
                spawner->desc->start(spawner);
                copy->value = original->value;
            }
            beam->count = first->count;
        }
    }
    self->playerAccepted = IsSoleAcceptedObject(self, (void*)g_player);
    self->desc30()->enterState(self, self->initialState);
}

// Spreads the next-step times of the world's timed groups that are not off evenly over one step,
// so that they do not all look along their beams in the same frame; clears the dirty flag.
void StaggerGroupOffsets()
{
    ListFrame unused;   // retail reserves its stack frame (without it the frame goes)
    s32 count = 0;
    TimedGroup* group = (TimedGroup*)g_currentWorld->timedGroups.head;
    while (group != 0) {
        if (group->state != TIMED_STATE_OFF) {
            count++;
        }
        group = group->listNext;
    }
    if (count != 0) {
        s32 index = 0;
        group = (TimedGroup*)g_currentWorld->timedGroups.head;
        while (group != 0) {
            if (group->state != TIMED_STATE_OFF) {
                group->nextStepTime = g_gameClock.time + (TIMED_GROUP_STEP_TIME / (f32)count) * (f32)index;
                index++;
            }
            group = group->listNext;
        }
    }
    g_groupStaggerDirty = 0;
}

// Lets the object's class change the state the update picked (slot 72, when it has one).
static inline void ChooseNextTimedState(TimedObject* self, s32* state)
{
    if (self->desc30()->chooseNextState) {
        self->desc30()->chooseNextState(self, state);
    }
}

// Clamps a value to lo..hi.
static inline f32 ClampRange(f32 value, f32 lo, f32 hi)
{
    if (value < lo) {
        return lo;
    }
    if (hi < value) {
        return hi;
    }
    return value;
}

// Slot 17 of class 0x31, every frame: moves the fade by its rate (within 0..1), re-staggers the
// groups when asked, and steps the state machine: begin turns armed after beginDuration, tripped
// turns ending at once, ending turns off (or begins again when repeating) after endDuration, and
// repeat-ending turns off after repeatEndDuration. In every state but off (and those two
// endings' time-outs) the class may change the result, which is then entered.
void UpdateTimedGroup(TimedGroup* self, f32 dt)
{
    s32 state;

    UpdateTimedObject(self, dt);
    self->fade = ClampRange(self->fade + dt * self->fadeRate, 0.0f, 1.0f);
    if (g_groupStaggerDirty)
        StaggerGroupOffsets();
    state = self->state;
    switch (state) {
    case TIMED_STATE_BEGIN:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime)
            state = TIMED_STATE_ARMED;
        ChooseNextTimedState(self, &state);
        break;
    case TIMED_STATE_TRIPPED:
        state = TIMED_STATE_ENDING;
        ChooseNextTimedState(self, &state);
        break;
    case TIMED_STATE_ENDING:
        // the two asks stay apart (one after the if changes the code)
        if (self->endDuration < g_gameClock.time - self->stateStartTime) {
            if (self->repeating == 0) {
                state = TIMED_STATE_OFF;
                break;
            }
            if (self->repeating != 1)
                break;
            state = TIMED_STATE_REPEAT_BEGIN;
            ChooseNextTimedState(self, &state);
            break;
        }
        ChooseNextTimedState(self, &state);
        break;
    case TIMED_STATE_REPEAT_BEGIN:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime)
            state = TIMED_STATE_REPEAT_ARMED;
        ChooseNextTimedState(self, &state);
        break;
    case TIMED_STATE_ARMED:
    case TIMED_STATE_REPEAT_ARMED:
    case TIMED_STATE_REPEAT_TRIPPED:
        ChooseNextTimedState(self, &state);
        break;
    case TIMED_STATE_REPEAT_ENDING:
        if (self->repeatEndDuration < g_gameClock.time - self->stateStartTime)
            state = TIMED_STATE_OFF;
        else
            ChooseNextTimedState(self, &state);
        break;
    case TIMED_STATE_OFF:
        break;
    }
    self->desc30()->enterState(self, state);
}

// Freezes or unfreezes a timed group's collider and keeps it on the world's list of staggered
// groups (off the list while frozen); the stagger is recomputed next time.
void SetStaggeredColliderFrozen(TimedGroup* self, s32 frozen)
{
    SetColliderFrozen(self, frozen);
    if (frozen != 0) {
        if (self->inList != 0) {
            RemoveFromList(&self->world->timedGroups, self);
            self->inList = 0;
        }
    } else {
        AppendToList(&self->world->timedGroups, self);
        self->inList = 1;
    }
    g_groupStaggerDirty = 1;
}

// Slot 37 of class 0x31, when drawn: the collider, then (unless off) each beam: its path in the
// world, cut where it hit an object, drawn segment by segment with the beam object up to the
// ramp's length (ComputeTimedGroupRamp). The begin, armed and tripped states record the length
// drawn (fallScale), from which the ending states shrink the beam. The beam object is the
// group's first or second by state, or the world's default.
void DrawTimedGroup(TimedGroup* self, void* camera, void* transform)
{
    DrawCollider(self, camera, transform);
    s32 state = self->state;
    if (state == TIMED_STATE_OFF || state < 0) return;
    PlacedObject* beamObject;
    if (state < TIMED_STATE_REPEAT_BEGIN) {
        beamObject = self->firstBeamObject;
    } else if (state < TIMED_STATE_OFF) {
        beamObject = self->secondBeamObject;
    } else {
        return;
    }
    if (beamObject == 0) {
        beamObject = (PlacedObject*)self->world->keyedObjects[TIMED_KEYED_BEAM_OBJECT];
        if (beamObject == 0) return;
    }
    PushBackMemoryMark();
    Vec4* points = (Vec4*)AllocateBackMemory(self->widestCurveCount * sizeof(Vec4));
    for (s32 i = 0; i < self->groupCount; i++) {
        TimedGroupChild* beam = &self->groups[i];
        f32 drawnLength = 0.0f;
        DrawPoints* curve = (DrawPoints*)((GroupCurveObject*)beam->child)->curve;
        s32 pointCount = curve->count;
        f32 rampLength = ComputeTimedGroupRamp(self, beam);
        // A beam that hit something ends at the hit point
        if (beam->hit != 0) {
            s32 cutCount = beam->hitSegment + 2;
            if (cutCount < pointCount) pointCount = cutCount;
        }
        s32 k;
        for (k = 0; k < pointCount; k++) {
            TransformPointBetweenFrames(self, 0, &curve->points[k], &points[k]);
        }
        if (beam->hit != 0) {
            points[beam->hitSegment + 1] = beam->hitPoint;
        }
        for (k = 0; k < pointCount - 1; k++) {
            u128 step = Vu0::Sub(Vu0::Q(points[k]), Vu0::Q(points[k + 1]));
            f32 segmentLength = Vu0::ToFloat(Vu0::Sqrt(Vu0::Dot(step, step)));
            f32 remaining = rampLength - drawnLength;
            // The segment the ramp ends in stops partway: its end moves back to that point
            if (remaining < segmentLength) {
                f32 t = remaining / segmentLength;
                u128 startWeight = Vu0::Scalar(1.0f - t);
                u128 start = Vu0::Q(points[k]);
                u128 endWeight = Vu0::Scalar(t);
                u128 end = Vu0::Q(points[k + 1]);
                Vu0::Q(points[k + 1]) = Vu0::MulXSum(start, startWeight, end, endWeight);
            }
            DrawBeamBetweenPoints(beamObject, (PlacedObject*)camera, &points[k], &points[k + 1], 1.0f, transform != 0 ? ((ScaledTransform*)transform)->outerFade : 1.0f);
            drawnLength += segmentLength;
            if (rampLength < drawnLength) break;
        }
        switch (self->state) {
        case TIMED_STATE_BEGIN:
        case TIMED_STATE_ARMED:
        case TIMED_STATE_TRIPPED:
        case TIMED_STATE_REPEAT_BEGIN:
        case TIMED_STATE_REPEAT_ARMED:
        case TIMED_STATE_REPEAT_TRIPPED:
            beam->fallScale = drawnLength;
            break;
        }
    }
    PopBackMemoryMark();
}

// The filter of a timed group's sphere query: whether a collider can cut its beams. Not a part
// left out of queries, one of the group's own body or one the group ignores; not invisible Sly
// when he has the vault's invisibility rewards; and only with bit 32 of its flags clear.
s32 IsTimedGroupCandidate(TimedObject* self, Collider* collider)
{
    if ((collider->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) != 0 || collider->root == self->root || IsObjectExcluded(self, collider) != 0) {
        return 0;
    }
    if ((void*)collider == (void*)g_player && ((Player*)collider)->state == PLAYER_STATE_CONTEXT && ((Player*)collider)->contextMode == PLAYER_CONTEXT_MODE_INVISIBLE) {
        if ((GetUsableVaultRewards() & (VAULT_REWARD_INVISIBILITY | VAULT_REWARD_INVISIBLE_MOVE)) != 0) {
            return 0;
        }
    }
    s64 highFlags = collider->flagsHi;   // widened and narrowed again, as retail reads it
    return ((s32)highFlags & 1) == 0;
}

// Slot 72 of class 0x31, from UpdateTimedGroup: once per step (staggered across the groups),
// walks each beam's path in the world segment by segment up to the ramp's length and looks for
// the nearest object crossing each segment. A group after the player alone tests him on the
// segments in view (invisible Sly with the vault's rewards slips through); otherwise every
// candidate near the segment is tested. The first hit within the ramp cuts the beam there; an
// accepted object trips the group, and the repeat-tripped beam burns the player. A cut beam of
// the repeating states holds its effect spawners at the cut, the others' are stopped.
void ChooseTimedGroupState(TimedGroup* self, s32* state)
{
    ColliderSpan span;
    Vec4 start;
    Vec4 end;
    Vec4 middle;
    if (g_gameClock.time < self->nextStepTime) {
        return;
    }
    self->nextStepTime = g_gameClock.time + TIMED_GROUP_STEP_TIME;
    PushBackMemoryMark();
    Vec4* points = (Vec4*)AllocateBackMemory(self->widestCurveCount * sizeof(Vec4));
    for (s32 i = 0; i < self->groupCount; i++) {
        TimedGroupChild* beam = &self->groups[i];
        f32 walkedLength = 0.0f;
        s32 k;
        s32 holdSpawners = 0;
        f32 rampLength = ComputeTimedGroupRamp(self, beam);
        DrawPoints* curve = (DrawPoints*)((GroupCurveObject*)beam->child)->curve;
        s32 pointCount = curve->count;
        beam->hit = 0;
        for (k = 0; k < pointCount; k++) {
            TransformPointBetweenFrames(self, 0, &curve->points[k], &points[k]);
        }
        for (k = 0; k < pointCount - 1; k++) {
            s32 searchAround = 1;
            Collider* hit = 0;
            Vu0::Q(start) = Vu0::Q(points[k]);
            Vu0::Q(end) = Vu0::Q(points[k + 1]);
            Vu0::Q(middle) = Vu0::MulXSum(Vu0::Q(start), Vu0::Scalar(0.5f), Vu0::Q(end), Vu0::Scalar(0.5f));
            f32 segmentLength = Vu0::Distance(start, end);
            f32 radius = segmentLength * 0.5f;
            if (self->playerAccepted != 0) {
                // Only a segment whose sphere is inside the camera's side planes is looked at
                Camera* camera = g_camera;
                u128 ones = Vu0::Ones();
                u128 fromCamera = Vu0::Sub(Vu0::Q(middle), Vu0::Q(camera->position));
                u32 outside = Vu0::PlaneSigns(Vu0::Q(camera->planes[0]), Vu0::Q(camera->planes[1]), Vu0::Q(camera->planes[2]), fromCamera, ones, Vu0::Scalar(radius)) ^ 0xF0;
                searchAround = outside == 0;
                if (searchAround && g_player != 0 && self->sensesPlayer == 1) {
                    if (g_player->state != PLAYER_STATE_CONTEXT || g_player->contextMode != PLAYER_CONTEXT_MODE_INVISIBLE || (GetUsableVaultRewards() & (VAULT_REWARD_INVISIBILITY | VAULT_REWARD_INVISIBLE_MOVE)) == 0) {
                        hit = (Collider*)FindNearestSpanObject(0, &start, &end, 1, (Collider**)&g_player, &span);
                        searchAround = 0;
                    }
                }
            }
            if (searchAround) {
                s32 count;
                Collider** list;
                PushBackMemoryMark();
                GatherCollidersInSphere(self->world, 0, radius, &middle, (s32 (*)(void*, Collider*))IsTimedGroupCandidate, self, &count, &list);
                hit = (Collider*)FindNearestSpanObject(0, &start, &end, count, list, &span);
                PopBackMemoryMark();
            }
            if (hit != 0) {
                s32 withinRamp = walkedLength + Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Vec::Of(start), Vu0::Vec::Of(span.q[0])))) < rampLength;
                if (withinRamp) {
                    Vu0::Q(beam->hitPoint) = Vu0::Q(span.q[0]);
                    beam->hitSegment = k;
                    beam->hit = hit;
                    if (*state < TIMED_STATE_OFF) {
                        holdSpawners = *state >= TIMED_STATE_REPEAT_BEGIN;
                    }
                    if (IsObjectInAcceptLists(self, hit) != 0) {
                        switch (*state) {
                        case TIMED_STATE_ARMED:
                            *state = TIMED_STATE_TRIPPED;
                            break;
                        case TIMED_STATE_REPEAT_ARMED:
                            *state = TIMED_STATE_REPEAT_TRIPPED;
                            // fall through: the trip burns at once
                        case TIMED_STATE_REPEAT_BEGIN:
                        case TIMED_STATE_REPEAT_TRIPPED:
                        case TIMED_STATE_REPEAT_ENDING:
                            if (*state == TIMED_STATE_REPEAT_TRIPPED && hit == (Collider*)g_player) {
                                HitRequest burn;
                                InitHitRequest(&burn, HIT_KIND_BURN, self);
                                if (g_player->desc06()->applyHit(g_player, &burn) != 0) {
                                    StopTrackPlayer(self);
                                }
                            }
                            break;
                        }
                        self->desc30()->enterState(self, *state);
                    }
                    break;
                }
            }
            walkedLength += segmentLength;
            if (rampLength < walkedLength) {
                break;
            }
        }
        // A cut beam of the repeating states holds its spawners at the cut, but the spawner
        // flagged at load only for a hit object that pins it
        for (s32 j = 0; j < beam->count; j++) {
            TimedGroupEntry* entry = &beam->items[j];
            Collider* hit;
            if (holdSpawners && (hit = beam->hit) != 0 && ((hit->colliderFlags & COLLIDER_FLAG_PINS_BEAM_SPARKS) != 0 || entry->value == 0)) {
                // the record's direction (at 0x60) takes the surface normal at the cut
                Quad16* record = (Quad16*)GetOwnSpawnRecord((EffectSpawner*)entry->obj, 1);
                record[6] = span.q[2];
                TransformPointBetweenFrames(0, self, (Vec4*)&span.q[0], &start);
                PlacedObject* spawner = (PlacedObject*)entry->obj;
                spawner->desc02()->setPosition(spawner, &start);
                ResumeEffectSpawner((EffectSpawner*)entry->obj);
            } else {
                StopEffectSpawner((EffectSpawner*)entry->obj);
            }
        }
    }
    PopBackMemoryMark();
}

// Slot 73 of class 0x31: sets whether the group repeats and arms it (repeat-armed when it does).
void SetTimedGroupMode(TimedGroup* self, s32 repeating)
{
    s32 state = TIMED_STATE_REPEAT_ARMED;
    self->repeating = repeating;
    if (!repeating) {
        state = TIMED_STATE_ARMED;
    }
    self->desc30()->enterState(self, state);
}

// Slot 74 of class 0x31: asks a group that is not off to end (repeat-ending when it repeats).
void RequestTimedGroupEnd(TimedGroup* self)
{
    if (self->state == TIMED_STATE_OFF) {
        return;
    }
    s32 state = TIMED_STATE_REPEAT_ENDING;
    if (!self->repeating) {
        state = TIMED_STATE_ENDING;
    }
    self->desc30()->enterState(self, state);
}

// Slot 75 of class 0x31: a group in its first run (begin, armed or tripped) ends; from now on
// it repeats.
void FinishTimedGroup(TimedGroup* self)
{
    if (self->state < TIMED_STATE_ENDING) {
        if (self->state >= TIMED_STATE_BEGIN) {
            self->desc30()->enterState(self, TIMED_STATE_ENDING);
        }
    }
    self->repeating = 1;
}

// Slot 77 of class 0x31: a group coming on (from no state or off) starts its hum; the ending
// states stop every beam's effect spawners; turning off fades the hum out over the end duration,
// takes the group out of its parent and re-staggers the groups. Then the common state change.
void EnterTimedGroupState(TimedGroup* self, s32 state)
{
    s32 oldState = self->state;
    if (oldState == state) return;
    if (oldState == TIMED_STATE_NONE || oldState == TIMED_STATE_OFF) {
        f32 noPitch = 0.0f;
        f32 farRange = 1000.0f, nearRange = 100.0f, volume = 0.4f;
        StartSoundEffect(TIMED_SOUND_GROUP_HUM, (PlayingSound**)&self->sound, self, 0, farRange, nearRange, volume, noPitch, noPitch, 0, 0);
    }
    switch (state) {
    case TIMED_STATE_ENDING:
    case TIMED_STATE_REPEAT_ENDING:
        for (s32 i = 0; i < self->groupCount; i++) {
            TimedGroupChild* beam = &self->groups[i];
            for (s32 j = 0; j < beam->count; j++) StopEffectSpawner((EffectSpawner*)beam->items[j].obj);
        }
        break;
    case TIMED_STATE_OFF: {
        f32 endDuration;
        if (self->repeating == 0) endDuration = self->endDuration; else endDuration = self->repeatEndDuration;
        // in milliseconds, from whole seconds
        StopSoundRecord((PlayingSound*)self->sound, (s32)endDuration * 1000);
        self->desc->removeFromParent(self);
        g_groupStaggerDirty = 1;
        break;
    }
    default:
        break;
    }
    EnterTimedObjectState(self, state);
}

// The length a beam reaches now: its full length times a fraction by state. It grows over
// beginDuration in the begin states and stands at the group's fade while armed or tripped (the
// fade caps the growth too); in the ending states it shrinks from the length last drawn
// (fallScale) over the end duration; off it is 0.
f32 ComputeTimedGroupRamp(TimedGroup* self, TimedGroupChild* beam)
{
    f32 length = beam->riseScale;
    f32 fraction;
    f32 endDuration;
    switch (self->state) {
    case TIMED_STATE_BEGIN:
    case TIMED_STATE_REPEAT_BEGIN: {
        f32 beginDuration = self->beginDuration;
        if (beginDuration == 0.0f) {
            fraction = self->fade;
        } else {
            fraction = ClampRange((g_gameClock.time - self->stateStartTime) / beginDuration, 0.0f, self->fade);
        }
        break;
    }
    case TIMED_STATE_ARMED:
    case TIMED_STATE_TRIPPED:
    case TIMED_STATE_REPEAT_ARMED:
    case TIMED_STATE_REPEAT_TRIPPED:
        fraction = self->fade;
        break;
    case TIMED_STATE_ENDING:
    case TIMED_STATE_REPEAT_ENDING:
        endDuration = self->repeating == 0 ? self->endDuration : self->repeatEndDuration;
        if (endDuration == 0.0f) {
            fraction = 0.0f;
        } else {
            fraction = ClampRange(1.0f - (g_gameClock.time - self->stateStartTime) / endDuration, 0.0f, self->fade);
        }
        length = beam->fallScale;
        break;
    case TIMED_STATE_OFF:
        fraction = 0.0f;
        break;
    }
    return length * fraction;
}

// Sets the fade rate so that the group fades out in the given number of seconds.
void SetTimedGroupFadeOutTime(TimedGroup* self, f32 seconds)
{
    self->fadeRate = -1.0f / seconds;
}

// Sets the fade rate so that the group fades in in the given number of seconds.
void SetTimedGroupFadeInTime(TimedGroup* self, f32 seconds) { self->fadeRate = 1.0f / seconds; }

// Initialiser of the sequenced object: the timed object's, with no substate yet.
void InitSequencedObject(SequencedObject* self)
{
    InitTimedObject(self);
    self->substate = SEQUENCED_SUBSTATE_NONE;
}

// Slot 16 of class 0x32, at start: resolves its two links, draws itself in the repeating states
// unless a phase object was named and its beam with the world's default unless one was, clears
// its aim attachment's key, leaves its parts out of collider queries, holds still (both anchors
// locked) and enters its initial state.
void SetupSequencedObject(SequencedObject* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 2, g_sequencedObjectLinks);
    if (self->phaseObject == 0) {
        self->phaseObject = self;
    }
    if (self->beamObject == 0) {
        self->beamObject = (PlacedObject*)self->world->keyedObjects[TIMED_KEYED_BEAM_OBJECT];
    }
    if (self->aimAttachment != 0) {
        ((TimedAimRecord*)self->aimAttachment)->nearKey = 0;
    }
    self->colliderFlags |= COLLIDER_FLAG_PART_UNTOUCHABLE;
    SetColliderAnchors(self, TIMED_ANCHOR_LOCKED, 0, TIMED_ANCHOR_LOCKED, 0);
    self->desc30()->enterState(self, self->initialState);
}

// Slot 17 of class 0x32, every frame: steps the state machine. Begin turns armed after
// beginDuration, tripped turns ending at once, the endings turn off after endDuration; the
// armed states ask the class (ChooseSequencedObjectState); off begins again once the trigger is
// not held. The repeat-tripped state runs its substates: shrink, then burn the player (straight
// to growing back when he is immune), the beam, growing back, then repeat-armed again.
void UpdateSequencedObject(SequencedObject* self, f32 dt)
{
    s32 state;
    s32 substate;
    UpdateTimedObject(self, dt);
    state = self->state;
    switch (self->state) {
    case TIMED_STATE_BEGIN:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime) state = TIMED_STATE_ARMED;
        break;
    case TIMED_STATE_TRIPPED:
        state = TIMED_STATE_ENDING;
        break;
    case TIMED_STATE_ENDING:
        if (self->endDuration < g_gameClock.time - self->stateStartTime) state = TIMED_STATE_OFF;
        break;
    case TIMED_STATE_REPEAT_BEGIN:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime) state = TIMED_STATE_REPEAT_ARMED;
        break;
    case TIMED_STATE_ARMED:
    case TIMED_STATE_REPEAT_ARMED:
        // the call written out: through ChooseNextTimedState the argument moves swap
        if (self->desc30()->chooseNextState) {
            self->desc30()->chooseNextState(self, &state);
        }
        break;
    case TIMED_STATE_REPEAT_TRIPPED:
        substate = self->substate;
        switch (substate) {
        case SEQUENCED_SUBSTATE_SHRINK:
            if (g_player && g_player->desc06()->isImmuneToHit(g_player, HIT_KIND_BURN)) {
                substate = SEQUENCED_SUBSTATE_GROW;
            } else if (self->substate0Duration < g_gameClock.time - self->substateStartTime) {
                if (g_player) {
                    HitRequest burn;
                    InitHitRequest(&burn, HIT_KIND_BURN, self);
                    if (g_player->desc06()->applyHit(g_player, &burn)) {
                        substate = SEQUENCED_SUBSTATE_BEAM;
                        StopTrackPlayer(self);
                    }
                } else {
                    substate = SEQUENCED_SUBSTATE_BEAM;
                }
            }
            break;
        case SEQUENCED_SUBSTATE_BEAM:
            if (self->substate1Duration < g_gameClock.time - self->substateStartTime) substate = SEQUENCED_SUBSTATE_GROW;
            break;
        case SEQUENCED_SUBSTATE_GROW:
            if (self->substate2Duration < g_gameClock.time - self->substateStartTime) {
                substate = SEQUENCED_SUBSTATE_NONE;
                state = TIMED_STATE_REPEAT_ARMED;
            }
            break;
        }
        EnterSequencedSubstate(self, substate);
        break;
    case TIMED_STATE_REPEAT_ENDING:
        if (self->endDuration < g_gameClock.time - self->stateStartTime) state = TIMED_STATE_OFF;
        break;
    case TIMED_STATE_OFF:
        if (self->triggerHeld == 0) {
            switch (self->repeating) {
            case 0: state = TIMED_STATE_BEGIN; break;
            case 1: state = TIMED_STATE_REPEAT_BEGIN; break;
            }
        }
        break;
    }
    self->desc30()->enterState(self, state);
}

// Slot 37 of class 0x32, when drawn (not when off): the object, or in the repeating states its
// phase object, drawn at its place with its cross-section (y and z) scaled by state: growing
// from 0 over beginDuration, shrinking to 0 over endDuration, whole while armed or tripped. In
// the repeat-tripped substates it shrinks to its thinnest, sends its beam out to the player
// over substate1Duration while thin, then grows back.
void DrawSequencedObject(SequencedObject* self, void* camera, Quad16* transform)
{
    Vec4 scale;
    SequencedTransform drawTransform;
    Collider* drawn;
    if (self->state != TIMED_STATE_OFF) {
        BuildPlacedObjectTransform(self, transform, (ScaledTransform*)&drawTransform);
        switch (self->state) {
        case TIMED_STATE_BEGIN:
        case TIMED_STATE_REPEAT_BEGIN: {
            f32 grown;
            if (self->beginDuration == 0.0f) {
                grown = 1.0f;
            } else {
                grown = ClampRange((g_gameClock.time - self->stateStartTime) / self->beginDuration, 0.0f, 1.0f);
            }
            Vu0::Q(scale) = Vu0::Splat(grown);
            scale.x = 1.0f;
            break;
        }
        case TIMED_STATE_ENDING:
        case TIMED_STATE_REPEAT_ENDING: {
            f32 left;
            if (self->endDuration == 0.0f) {
                left = 0.0f;
            } else {
                left = ClampRange(1.0f - (g_gameClock.time - self->stateStartTime) / self->endDuration, 0.0f, 1.0f);
            }
            Vu0::Q(scale) = Vu0::Splat(left);
            scale.x = 1.0f;
            break;
        }
        case TIMED_STATE_ARMED:
        case TIMED_STATE_TRIPPED:
        case TIMED_STATE_REPEAT_ARMED:
            Vu0::Q(scale) = Vu0::Splat(1.0f);
            break;
        case TIMED_STATE_REPEAT_TRIPPED: {
            f32 width;
            scale.x = 1.0f;
            switch (self->substate) {
            case SEQUENCED_SUBSTATE_SHRINK:
                if (self->substate0Duration == 0.0f) {
                    width = SEQUENCED_THINNEST;
                } else {
                    width = 1.0f - (g_gameClock.time - self->substateStartTime) / self->substate0Duration;
                    // the floor tested twice, as retail does (ClampRange alone drops the
                    // first test)
                    if (width < SEQUENCED_THINNEST) {
                        width = SEQUENCED_THINNEST;
                        scale.z = scale.y = width;
                        break;
                    }
                    width = ClampRange(width, SEQUENCED_THINNEST, 1.0f);
                }
                scale.z = scale.y = width;
                break;
            case SEQUENCED_SUBSTATE_BEAM:
                if (g_player != 0 && self->beamObject != 0) {
                    // The beam's tail runs from the object to the player
                    f32 reached;
                    if (self->substate1Duration == 0.0f) {
                        reached = 1.0f;
                    } else {
                        reached = ClampRange((g_gameClock.time - self->substateStartTime) / self->substate1Duration, 0.0f, 1.0f);
                    }
                    Vec4 tail;
                    Vu0::Q(tail) = Vu0::MulXSum(Vu0::Q(self->worldPos), Vu0::Scalar(1.0f - reached), Vu0::Q(((Collider*)g_player)->worldPos), Vu0::Scalar(reached));
                    DrawBeamBetweenPoints(self->beamObject, (PlacedObject*)camera, &tail, &(g_player)->worldPos, SEQUENCED_BEAM_WIDTH, drawTransform.outerFade);
                }
                width = SEQUENCED_THINNEST;
                scale.z = scale.y = width;
                break;
            case SEQUENCED_SUBSTATE_GROW:
                if (self->substate2Duration == 0.0f) {
                    width = 1.0f;
                } else {
                    width = (g_gameClock.time - self->substateStartTime) / self->substate2Duration;
                    width = ClampRange(width, SEQUENCED_THINNEST, 1.0f);
                }
                scale.z = scale.y = width;
                break;
            }
            break;
        }
        }
        if (self->state >= 0) {
            if (self->state < TIMED_STATE_REPEAT_BEGIN) {
                drawn = self;
            } else if (self->state < TIMED_STATE_OFF) {
                drawn = self->phaseObject;
            }
        }
        BuildScaledTransformMatrix((f32*)&self->worldPos, (f32 (*)[4])&self->worldRot, (f32*)&scale, (f32 (*)[4])&drawTransform);
        drawn->desc02()->queueModelParts(drawn, camera, &drawTransform);
    }
}

// Slot 56 of class 0x32: a sequenced object may contact anything.
s32 TestSequencedObjectMayContact() { return 1; }

// The filter of a sequenced object's box query: whether a collider stands between it and the
// player. Not a part left out of queries, the body the player switched into, the object's own
// body or one it ignores; and only with bit 32 of its flags clear.
s32 IsSequencedObjectCandidate(TimedObject* self, Collider* collider)
{
    if ((collider->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) != 0 || (void*)collider->root == GetActiveSwitchedCollider() || collider->root == self->root || IsObjectExcluded(self, collider) != 0) {
        return 0;
    }
    s64 highFlags = collider->flagsHi;   // widened and narrowed again, as retail reads it
    return ((s32)highFlags & 1) == 0;
}

// Slot 72 of class 0x32, from the armed states: trips the object when it sees the player inside
// it with nothing standing between them. A player immune to burns is ignored; invisible Sly is
// never seen, a sneaking one only from behind his back (by which way the sneak faces), and one
// in a barrel only while it moves.
void ChooseSequencedObjectState(TimedObject* self, s32* state)
{
    Vec4 toPlayer;
    Collider** list;
    s32 count;
    if (g_player == 0) {
        return;
    }
    if (g_player->desc06()->isImmuneToHit(g_player, HIT_KIND_BURN) != 0) {
        return;
    }
    Player* player = g_player;
    if (IsPointInsideCollider(self, &player->worldPos) == 0) {
        return;
    }
    if (player == g_player && player->state == PLAYER_STATE_CONTEXT) {
        // The flat direction from the object to the player, against the way he faces
        Vu0::Q(toPlayer) = Vu0::Sub(Vu0::Q(player->worldPos), Vu0::Q(self->worldPos));
        toPlayer.z = 0.0f;
        Vu0::Q(toPlayer) = Vu0::NormalizeOr(Vu0::Q(toPlayer), Vu0::Q(g_unitXVector));
        switch (g_player->contextMode) {
        case PLAYER_CONTEXT_MODE_INVISIBLE:
            return;
        case PLAYER_CONTEXT_MODE_SNEAK:
            if (0.0f < Vu0::ToFloat(Vu0::Dot(Vu0::Q(toPlayer), Vu0::Q(g_player->worldRot.r[0])))) {
                return;
            }
            break;
        case PLAYER_CONTEXT_MODE_SNEAK_REVERSED:
            if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(toPlayer), Vu0::Q(g_player->worldRot.r[0]))) < 0.0f) {
                return;
            }
            break;
        case PLAYER_CONTEXT_MODE_BARREL:
            if (g_player->subState == PLAYER_SUBSTATE_CONTEXT_IDLE) {
                return;
            }
            break;
        }
    }
    // Trip when nothing stands between the object and the player
    PushBackMemoryMark();
    Vec4* playerPos = &player->worldPos;
    GatherCollidersInBox(self->world, 0, playerPos, &self->root->worldPos, (s32 (*)(void*, Collider*))IsSequencedObjectCandidate, self, &count, &list);
    if (FindNearestSpanObject(1, &self->worldPos, playerPos, count, list, 0) == 0) {
        *state = self->repeating == 0 ? TIMED_STATE_TRIPPED : TIMED_STATE_REPEAT_TRIPPED;
    }
    PopBackMemoryMark();
}

// Slot 73 of class 0x32: sets whether the object repeats and arms it (repeat-armed when it does).
void SetSequencedObjectMode(SequencedObject* self, s32 repeating)
{
    s32 state = TIMED_STATE_REPEAT_ARMED;
    self->repeating = repeating;
    if (!repeating) {
        state = TIMED_STATE_ARMED;
    }
    self->desc30()->enterState(self, state);
}

// Slot 74 of class 0x32: an object that is not off ends (repeat-ending when it repeats); a
// trigger that fired just now keeps it off until the trigger lets go.
void RequestSequencedObjectEnd(SequencedObject* self)
{
    if (self->state != TIMED_STATE_OFF) {
        self->desc30()->enterState(self, self->repeating == 0 ? TIMED_STATE_ENDING : TIMED_STATE_REPEAT_ENDING);
    }
    StateTrigger* trigger = self->trigger;
    if (trigger != 0) {
        if (trigger->state == 1) {
            if (__builtin_fabsf(g_gameClock.time - trigger->stateTime) < TIMED_TRIGGER_HOLD_TIME) {
                self->triggerHeld = trigger->state;
            }
        }
    }
}

// Slot 75 of class 0x32: the first time, the object turns repeating and ends (unless off).
void FinishSequencedObject(SequencedObject* self)
{
    if (self->repeating == 0) {
        self->repeating = 1;
        if (self->state != TIMED_STATE_OFF) {
            self->desc30()->enterState(self, TIMED_STATE_ENDING);
        }
    }
}

// Slot 77 of class 0x32: leaving repeat-tripped ends its substates, leaving off lets go of the
// held trigger, entering repeat-tripped starts the shrink; then the common state change.
void EnterSequencedObjectState(SequencedObject* self, s32 state)
{
    if (self->state != state) {
        // every state is listed, as retail's jump tables cover them (ifs change the code)
        switch (self->state) {
        case TIMED_STATE_NONE: case TIMED_STATE_BEGIN: case TIMED_STATE_ARMED: case TIMED_STATE_TRIPPED:
        case TIMED_STATE_ENDING: case TIMED_STATE_REPEAT_BEGIN: case TIMED_STATE_REPEAT_ARMED: case TIMED_STATE_REPEAT_ENDING:
            break;
        case TIMED_STATE_REPEAT_TRIPPED:
            EnterSequencedSubstate(self, SEQUENCED_SUBSTATE_NONE);
            break;
        case TIMED_STATE_OFF:
            self->triggerHeld = 0;
            break;
        }
        switch (state) {
        case TIMED_STATE_REPEAT_TRIPPED:
            EnterSequencedSubstate(self, SEQUENCED_SUBSTATE_SHRINK);
            break;
        case TIMED_STATE_BEGIN: case TIMED_STATE_ARMED: case TIMED_STATE_TRIPPED: case TIMED_STATE_ENDING:
        case TIMED_STATE_REPEAT_BEGIN: case TIMED_STATE_REPEAT_ARMED: case TIMED_STATE_REPEAT_ENDING: case TIMED_STATE_OFF:
            break;
        }
        EnterTimedObjectState(self, state);
    }
}

// Switches the sequenced object's substate and records when: the beam's sound stops when the
// beam ends and starts with it; the shrink sets the aim attachment's near key to 4 and growing
// back clears it [inference: the object turns to aim at the player while it fires].
void EnterSequencedSubstate(SequencedObject* self, s32 substate)
{
    if (self->substate == substate) return;
    // every substate is listed, as retail's jump tables cover them (an if changes the code)
    switch (self->substate) {
    case SEQUENCED_SUBSTATE_NONE:
        break;
    case SEQUENCED_SUBSTATE_SHRINK:
        break;
    case SEQUENCED_SUBSTATE_BEAM:
        StopSoundRecord((PlayingSound*)self->sound, 0);
        break;
    case SEQUENCED_SUBSTATE_GROW:
        break;
    }
    switch (substate) {
    case SEQUENCED_SUBSTATE_NONE:
        break;
    case SEQUENCED_SUBSTATE_SHRINK:
        if (self->aimAttachment != 0) {
            ((TimedAimRecord*)self->aimAttachment)->nearKey = 4;
        }
        break;
    case SEQUENCED_SUBSTATE_BEAM:
        StartSoundEffect(TIMED_SOUND_SEQUENCED_BEAM, (PlayingSound**)&self->sound, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        break;
    case SEQUENCED_SUBSTATE_GROW:
        if (self->aimAttachment != 0) {
            ((TimedAimRecord*)self->aimAttachment)->nearKey = 0;
        }
        break;
    }
    self->substate = substate;
    self->substateStartTime = g_gameClock.time;
}

// Initialiser of the blink object: the timed object's, with its three frame ranges and its
// blink frame unset (-1).
void InitBlinkObject(BlinkObject* self)
{
    InitTimedObject(self);
    self->animB.first = -1;
    self->animB.last = -1;
    self->animC.first = -1;
    self->animC.last = -1;
    self->animA.first = -1;
    self->animA.last = -1;
    self->blinkFrame = -1;
}

// Slot 16 of class 0x33, at start: takes the first element that steps frames (kind 1, with
// its cursor set) as the one it animates, and enters its initial state.
void SetupBlinkObject(BlinkObject* self)
{
    StartPlacedObject(self);
    for (s32 i = 0; i < self->elemCount; i++) {
        PlacedObjectElement* element = self->elems[i];
        if (element->kind == 1 && element->f14 != 0) {
            self->blinkElem = element;
            break;
        }
    }
    self->desc30()->enterState(self, self->initialState);
}

// Slot 17 of class 0x33, every frame: steps the state machine and shows the state's frame.
// Begin turns armed after beginDuration; armed turns ending (where it blinks) after
// blinkDuration unless that is negative, and asks the class otherwise
// (ChooseBlinkObjectState); ending turns off after endDuration; off begins again after
// restartDelay once the trigger is not held.
void UpdateBlinkObject(BlinkObject* self, f32 dt)
{
    s32 state;

    UpdateTimedObject(self, dt);
    state = self->state;
    switch (state) {
    case TIMED_STATE_BEGIN:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime) {
            state = TIMED_STATE_ARMED;
        }
        break;
    case TIMED_STATE_ARMED:
        if (0.0f <= self->blinkDuration) {
            if (self->blinkDuration < g_gameClock.time - self->stateStartTime) {
                state = TIMED_STATE_ENDING;
                break;
            }
        }
        ChooseNextTimedState(self, &state);
        break;
    case TIMED_STATE_ENDING:
        if (self->endDuration < g_gameClock.time - self->stateStartTime) {
            state = TIMED_STATE_OFF;
        }
        break;
    case TIMED_STATE_REPEAT_BEGIN:
        if (self->beginDuration < g_gameClock.time - self->stateStartTime) {
            state = TIMED_STATE_REPEAT_ARMED;
        }
        break;
    case TIMED_STATE_REPEAT_ARMED:
        if (0.0f <= self->blinkDuration) {
            if (self->blinkDuration < g_gameClock.time - self->stateStartTime) {
                state = TIMED_STATE_REPEAT_ENDING;
                break;
            }
        }
        ChooseNextTimedState(self, &state);
        break;
    case TIMED_STATE_REPEAT_ENDING:
        if (self->endDuration < g_gameClock.time - self->stateStartTime) {
            state = TIMED_STATE_OFF;
        }
        break;
    case TIMED_STATE_OFF:
        if (self->triggerHeld == 0) {
            if (self->restartDelay < g_gameClock.time - self->stateStartTime) {
                switch (self->repeating) {
                case 0:
                    state = TIMED_STATE_BEGIN;
                    break;
                case 1:
                    state = TIMED_STATE_REPEAT_BEGIN;
                    break;
                }
            }
        }
        break;
    }
    self->desc30()->enterState(self, state);
    SetBlinkObjectFrame(self);
}

// The event a blinking object sends an object other than the player that touched it: itself as
// source, the toucher as target at its position, and the unit z as velocity. The pointer is
// `const` so that the frame address goes straight into FillMemory's argument register
// (docs/toolchain/gcse.md, "A clear and a send of one event record").
inline void InitTouchEvent(ObjectEvent* const ev, BlinkObject* blinker, Collider* toucher, const Vec4* velocity)
{
    FillMemory(ev, 0, 0x40);
    ev->target = toucher;
    ev->source = blinker;
    ev->pos = toucher->worldPos;
    ev->velocity = *velocity;
}

// Slot 72 of class 0x33, from the armed states: for each contact of the object's body in which
// this object is the touched part and the other body is one it accepts, trips the object (unless
// it already did: it stays armed, EnterBlinkObjectState) and, in the repeating states, shocks
// the player (stopping the track it rides) or sends any other toucher an event.
void ChooseBlinkObjectState(BlinkObject* self, s32* state)
{
    HitRequest shock;
    ObjectEvent touch;
    Collider* body = (Collider*)self->root;
    s32 lastSide = 1;       // a contact has two ends: end[lastSide - side] is the other one
    ContactRow* row = body->contacts->head;
    if (row != 0) {
        do {
            BodyContact* contact = row->head;
            if (contact != 0) {
                do {
                    s32 side = body != contact->end[0].body;
                    ContactEnd* other = &contact->end[lastSide - side];
                    ContactEnd* own = &contact->end[side];
                    Collider* toucher = other->body;
                    if (own->part == self && IsObjectInAcceptLists(self, toucher) != 0) {
                        if (self->resuming == 0) {
                            *state = self->repeating == 0 ? TIMED_STATE_TRIPPED : TIMED_STATE_REPEAT_TRIPPED;
                        }
                        if (*state == TIMED_STATE_REPEAT_ARMED || *state == TIMED_STATE_REPEAT_TRIPPED) {
                            if (toucher == g_player) {
                                InitHitRequest(&shock, HIT_KIND_SHOCK, self);
                                if (g_player->desc05()->applyHit(g_player, &shock) != 0) {
                                    StopTrackPlayer(self);
                                }
                            } else {
                                InitTouchEvent(&touch, self, toucher, &g_unitZVector);
                                DeliverObjectEvent(&touch, 0, 0);
                            }
                        }
                    }
                    contact = contact->next;
                } while (contact != 0);
            }
            row = row->next;
        } while (row != 0);
    }
}

// Slot 73 of class 0x33: sets whether the object repeats and arms it (repeat-armed when it does).
void SetBlinkObjectMode(BlinkObject* self, s32 repeating)
{
    self->repeating = repeating;
    self->desc30()->enterState(self, repeating == 0 ? TIMED_STATE_ARMED : TIMED_STATE_REPEAT_ARMED);
}

// Slot 74 of class 0x33: the same as RequestSequencedObjectEnd, for a blink object.
void RequestBlinkObjectEnd(BlinkObject* self)
{
    if (self->state != TIMED_STATE_OFF) {
        self->desc30()->enterState(self, self->repeating == 0 ? TIMED_STATE_ENDING : TIMED_STATE_REPEAT_ENDING);
    }
    StateTrigger* trigger = self->trigger;
    if (trigger != 0) {
        if (trigger->state == 1) {
            if (__builtin_fabsf(g_gameClock.time - trigger->stateTime) < TIMED_TRIGGER_HOLD_TIME) {
                self->triggerHeld = trigger->state;
            }
        }
    }
}

// Slot 75 of class 0x33: the object turns repeating; one without a blink time of its own (a
// negative blinkDuration) now leaves its armed state for the ending.
void FinishBlinkObject(BlinkObject* self)
{
    self->repeating = 1;
    if (self->blinkDuration < 0.0f) {
        self->resuming = 0;
        switch (self->state) {
        case TIMED_STATE_ARMED:
            self->desc30()->enterState(self, TIMED_STATE_ENDING);
            break;
        case TIMED_STATE_REPEAT_ARMED:
            self->desc30()->enterState(self, TIMED_STATE_REPEAT_ENDING);
            break;
        }
    }
}

// Slot 77 of class 0x33: leaving an armed state stops its sound and keeps its start time;
// leaving off lets go of the trigger and the trip. The armed states start their sound. A trip
// marks the object as tripped (resuming) and then puts it straight back into the armed state it
// came from, with that state's start time, so that its timing goes on.
void EnterBlinkObjectState(BlinkObject* self, s32 state)
{
    if (self->state == state) return;
    switch (self->state) {
    case TIMED_STATE_ARMED:
    case TIMED_STATE_REPEAT_ARMED:
        StopSoundRecord((PlayingSound*)self->sound, 0);
        self->savedStartTime = self->stateStartTime;
        break;
    case TIMED_STATE_OFF:
        self->triggerHeld = 0;
        self->resuming = 0;
        break;
    }
    switch (state) {
    case TIMED_STATE_ARMED:
        StartSoundEffect(TIMED_SOUND_BLINK_ARMED, (PlayingSound**)&self->sound, self, 0, 2000.0f, 500.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        break;
    case TIMED_STATE_TRIPPED:
    case TIMED_STATE_REPEAT_TRIPPED:
        self->resuming = 1;
        break;
    case TIMED_STATE_ENDING:
    case TIMED_STATE_REPEAT_BEGIN:
    case TIMED_STATE_REPEAT_ENDING:
        break;
    case TIMED_STATE_REPEAT_ARMED:
        StartSoundEffect(TIMED_SOUND_BLINK_REPEAT_ARMED, (PlayingSound**)&self->sound, self, 0, 2000.0f, 500.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        break;
    }
    EnterTimedObjectState(self, state);
    if (self->resuming != 0 && (state == TIMED_STATE_TRIPPED || state == TIMED_STATE_REPEAT_TRIPPED)) {
        self->state = (state == TIMED_STATE_TRIPPED) ? TIMED_STATE_ARMED : TIMED_STATE_REPEAT_ARMED;
        self->stateStartTime = self->savedStartTime;
    }
}

// Shows the frame of the object's element for its state: range A in begin and off, B while
// armed, C while repeat-armed, stepped over the range's time from when the state began. The
// endings blink, blinkRate times a second, between the fixed blinkFrame and the armed state's
// range (timed from when that state began). Each case reads its range's fields itself (a shared
// reader merges the cases' loads).
void SetBlinkObjectFrame(BlinkObject* self)
{
    s32 first, last, mode, frame;
    f32 duration, start;

    switch (self->state) {
    case TIMED_STATE_BEGIN:
    case TIMED_STATE_REPEAT_BEGIN:
    case TIMED_STATE_OFF:
        first = self->animA.first;
        last = self->animA.last;
        duration = self->animA.duration;
        mode = self->animA.mode;
        start = self->stateStartTime;
        break;
    case TIMED_STATE_ARMED:
        first = self->animB.first;
        last = self->animB.last;
        duration = self->animB.duration;
        mode = self->animB.mode;
        start = self->stateStartTime;
        break;
    case TIMED_STATE_ENDING:
        frame = (s32)((g_gameClock.time - self->stateStartTime) / (1.0f / self->blinkRate)) % 2;
        if (frame != 0) {
            first = self->animB.first;
            last = self->animB.last;
            duration = self->animB.duration;
            mode = self->animB.mode;
            start = self->savedStartTime;
        } else {
            first = self->blinkFrame;
            last = first;
        }
        break;
    case TIMED_STATE_REPEAT_ENDING:
        frame = (s32)((g_gameClock.time - self->stateStartTime) / (1.0f / self->blinkRate)) % 2;
        if (frame != 0) {
            first = self->animC.first;
            last = self->animC.last;
            duration = self->animC.duration;
            mode = self->animC.mode;
            start = self->savedStartTime;
        } else {
            first = self->blinkFrame;
            last = first;
        }
        break;
    case TIMED_STATE_REPEAT_ARMED:
        first = self->animC.first;
        last = self->animC.last;
        duration = self->animC.duration;
        mode = self->animC.mode;
        start = self->stateStartTime;
        break;
    }

    // Step through the range over its duration: around and around, or forth and back (where a
    // period of 2 * count - 2 steps visits the ends once)
    s32 count = last - first + 1;
    if (count == 1 || duration <= 0.0f) {
        frame = first;
    } else {
        switch (mode) {
        case FRAME_RANGE_LOOP:
            frame = (s32)((g_gameClock.time - start) / (duration / (f32)count)) % count;
            break;
        case FRAME_RANGE_PING_PONG: {
            s32 period = count * 2 - 2;
            frame = (s32)((g_gameClock.time - start) / (duration / (f32)period)) % period;
            if (frame >= count)
                frame -= (frame - count + 1) * 2;   // on the way back (period - frame; written so, the code changes)
            break;
        }
        }
        frame += first;
    }
    // the cursor at 0x10 of the element overlaps PlacedObjectElement::f14 (no field of PlacedObjectElement covers it)
    SetCursorFrame((AnimCursor*)((u8*)self->blinkElem + 0x10), frame);
}
