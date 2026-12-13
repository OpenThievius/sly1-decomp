// SPDX-License-Identifier: CC0-1.0
// The file from 0x1B5588 to 0x1B6EC8 (its .rodata from 0x24D268, its .data from 0x274548): the
// vector copies, the triangle animator's cursor over a strip's triangles, the mapping of Shift-JIS
// text to the font's character codes, the object kept at the camera, the free-list slot pools,
// and the state graph with its walkers, which move an object along the graph's edges by their
// animations toward a target state and tell the script of each change. Its end is a choice:
// retail shows no file edge between the state walker and the flashlight guard after it
// (flashlight_guard.cpp, whose head gives the range the cut could lie in), and the cut is by role,
// where the class 0x09 methods begin. Its name is ours, after its largest family, the state
// walker. Written for this project from what retail's code does.
#include "common.h"
#include "asm_functions.h"
#include "transform_object.h"
#include "shapes.h"
#include "script_value.h"
#include "cursor_animator.h"
#include "switched_collider.h"
#include "list_iter.h"
#include "collider.h"
#include "state_graph.h"
#include "camera_positioned_object.h"
#include "world.h"
#include "attachment.h"
#include "state_walker.h"
#include "animation.h"
#include "queued_call.h"
#include "globals.h"
#include "asm_func.h"
#include "placed_object.h"
#include "base_object.h"
#include "vu0.h"
#include "game_clock.h"
#include "object_finder.h"
#include "point2.h"
#include "model_part_request.h"
#include "functions/anim_record.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/effect_spawner.h"
#include "functions/placed_object.h"
#include "functions/placed_object_model.h"
#include "functions/object_list.h"
#include "functions/state_walker.h"
#include "functions/text_format.h"
#include "functions/math_helpers.h"
#include "functions/heap.h"
#include "functions/pose_source.h"
#include "functions/world.h"

// A Shift-JIS code and the character it stands for (MapCharToCode reads the tables).
struct SjisCharEntry { u16 code; u16 id; };

// StripPoint::flags: no triangle of the strip ends at this point.
#define STRIP_POINT_FLAG_NO_TRIANGLE 0x8000

// StateEdge::flags.
#define STATE_EDGE_FLAG_TWO_WAY 0x1   // can be walked from b to a too (its animation backwards)
#define STATE_EDGE_FLAG_CUT_SHORT 0x2 // a new target ends it at once (SetStateWalkerTarget)

extern const ClassHead g_stateWalkerMethods;

extern "C" void* FillMemory(void* p, s32 value, s32 size);

// The file's .data.
s32 g_stripOrderEven[4] = { 0, 1, 2, 0 };
s32 g_stripNextEven[4] = { 2, 0, 1, 0 };
s32 g_stripOrderOdd[4] = { 0, 2, 1, 0 };
s32 g_stripNextOdd[4] = { 1, 0, 2, 0 };
SjisCharEntry g_sjisCharTable[34] = {
    { 0x8140, 0x0020 }, { 0x8149, 0x0021 }, { 0x8168, 0x0022 }, { 0x8194, 0x0023 },
    { 0x8190, 0x0024 }, { 0x8193, 0x0025 }, { 0x8195, 0x0026 }, { 0x8166, 0x0027 },
    { 0x8169, 0x0028 }, { 0x816A, 0x0029 }, { 0x8196, 0x002A }, { 0x817B, 0x002B },
    { 0x8143, 0x002C }, { 0x817C, 0x002D }, { 0x8144, 0x002E }, { 0x815E, 0x002F },
    { 0x8146, 0x003A }, { 0x8147, 0x003B }, { 0x8171, 0x003C }, { 0x8181, 0x003D },
    { 0x8172, 0x003E }, { 0x8148, 0x003F }, { 0x8197, 0x0040 }, { 0x816D, 0x005B },
    { 0x818F, 0x005C }, { 0x816E, 0x005D }, { 0x814F, 0x005E }, { 0x8151, 0x005F },
    { 0x8165, 0x0060 }, { 0x816F, 0x007B }, { 0x8162, 0x007C }, { 0x8170, 0x007D },
    { 0x8150, 0x007E }, { 0x0000, 0x0000 }
};
SjisCharEntry g_sjisCharRanges[4] = {
    { 0x824F, 0x0030 }, { 0x8260, 0x0041 }, { 0x8281, 0x0061 }, { 0x0000, 0x0000 }
};

// Copies a three-float vector.
void CopyVec3(Vec3* dst, Vec3* src)
{
    dst->x = src->x;
    dst->y = src->y;
    dst->z = src->z;
}

// Copies a two-float point.
void CopyVec2(Point2* dst, Point2* src)
{
    dst->x = src->x;
    dst->y = src->y;
}

// Drops the first entry of a three-entry window: the other two move down.
template <class T>
static inline void DropFirst(T* window)
{
    MoveMemory(window, window + 1, 2 * sizeof(T));
}

// value limited to low..high.
static inline f32 ClampBetween(f32 value, f32 low, f32 high)
{
    if (value < low) {
        return low;
    }
    if (high < value) {
        return high;
    }
    return value;
}

// The triangle animator's followObject method (g_triangleAnimatorMethods): where the segment
// between the objects at LinkRecord::second and followed crosses the strip, the strip's coordinates
// there, offset, clamped and eased into the cursor.
void UpdateTriangleAnimatorCursor(TriangleAnimator* self, PlacedObject* obj, ModelPartRequest* drawn)
{
    if (self->cursor.record == NULL || drawn->fn != DrawModelPart) {
        return;
    }
    Vec4 segmentStart;
    Vec4 segmentEnd;
    Vec4 tri[3];
    Point2 uv[3];
    Vec4 edge[3];
    f32 hitU;
    f32 hitV;
    // The segment's ends, in the object's frame.
    BaseObject* end = obj->linkRecord->second;
    TransformPointBetweenFrames((PlacedObject*)end->parent, obj, (Vec4*)&((TransformObject*)end)->pos, &segmentStart);
    end = obj->linkRecord->followed;
    TransformPointBetweenFrames((PlacedObject*)end->parent, obj, (Vec4*)&((TransformObject*)end)->pos, &segmentEnd);
    // Walk the strip's triangles, each made of the last three points, until one is crossed.
    CopyVec3((Vec3*)&tri[1], (Vec3*)&self->points[0]);
    CopyVec3((Vec3*)&tri[2], (Vec3*)&self->points[1]);
    CopyVec2(&uv[1], (Point2*)&self->coords[0]);
    CopyVec2(&uv[2], (Point2*)&self->coords[1]);
    for (s32 i = 2; i < self->count; i++) {
        s32* order;
        s32* next;
        if (i & 1) {
            order = g_stripOrderOdd;
            next = g_stripNextOdd;
        } else {
            order = g_stripOrderEven;
            next = g_stripNextEven;
        }
        DropFirst(tri);
        DropFirst(uv);
        CopyVec3((Vec3*)&tri[2], (Vec3*)&self->points[i]);
        CopyVec2(&uv[2], (Point2*)&self->coords[i]);
        StripPoint* point = &self->points[i];
        if (point->flags & STRIP_POINT_FLAG_NO_TRIANGLE) {
            continue;
        }
        // The triangle's plane; skip it when both ends lie on the same side.
        Vec4 normal;
        Vec4 crossing;
        s32 j;
        for (j = 0; j < 3; j++) {
            Vu0::Q(edge[j]) = Vu0::Sub(Vu0::Q(tri[order[(j + 1) % 3]]), Vu0::Q(tri[order[j]]));
        }
        Vu0::Vec e0 = Vu0::Vec::Of(edge[0]);
        Vu0::Vec e2 = Vu0::Vec::Of(edge[2]);
        Vu0::Vec c;
        {
            Vec4 neg;
            Vu0::Q(neg) = Vu0::FromFloat(-1.0f);
            c = Vu0::Cross(e0, Vu0::MulX(e2, Vu0::Vec::Of(neg)));
        }
        Vu0::Q(normal) = Vu0::DivX(c, Vu0::Length(c)).q;
        f32 d0 = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Vec::Of(normal), Vu0::Vec::Of(tri[0])));
        f32 dEnd = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Vec::Of(normal), Vu0::Vec::Of(segmentEnd))) - d0;
        f32 dStart = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Vec::Of(normal), Vu0::Vec::Of(segmentStart))) - d0;
        if (dEnd >= 0.0f && dStart >= 0.0f) {
            continue;
        }
        if (dEnd < 0.0f && dStart < 0.0f) {
            continue;
        }
        // Where the segment crosses the plane, and that point's strip coordinates from its
        // distances to the edges; it is inside when it is behind all three.
        f32 fraction = dEnd / (dEnd - dStart);
        Vu0::Q(crossing) = Vu0::Add(Vu0::MulX(Vu0::Vec::Of(segmentEnd), Vu0::Vec::Scalar(1.0f - fraction)), Vu0::MulX(Vu0::Vec::Of(segmentStart), Vu0::Vec::Scalar(fraction))).q;
        f32 sumU = 0.0f;
        f32 sumV = 0.0f;
        for (j = 0; j < 3; j++) {
            Vec4 edgeNormal;
            Vu0::Vec e = Vu0::Cross(Vu0::Vec::Of(edge[j]), Vu0::Vec::Of(normal));
            Vu0::Q(edgeNormal) = Vu0::DivX(e, Vu0::Length(e)).q;
            f32 dEdge = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Vec::Of(edgeNormal), Vu0::Vec::Of(tri[order[j]])));
            f32 dCrossing = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Vec::Of(edgeNormal), Vu0::Vec::Of(crossing))) - dEdge;
            if (0.0f < dCrossing) {
                break;
            }
            // The share of the opposite corner: the crossing's distance to this edge over the corner's.
            f32 weight = dCrossing / (Vu0::ToFloatMoved(Vu0::Dot(Vu0::Vec::Of(edgeNormal), Vu0::Vec::Of(tri[next[j]]))) - dEdge);
            sumU += weight * uv[next[j]].x;
            sumV += weight * uv[next[j]].y;
        }
        if (j >= 3) {
            hitU = sumU;
            hitV = sumV;
            break;
        }
    }
    // Ease the cursor toward the coordinates, flipped, offset and clamped.
    Vec3 ramp = { 1.0f, 0.1f, 0.1f };
    f32 flippedU = 1.0f - hitU;
    f32 flippedV = 1.0f - hitV;
    f32 cursorU = ClampBetween(flippedU - self->uOffset, self->uMin, self->uMax);
    f32 cursorV = ClampBetween(flippedV - self->vOffset, self->vMin, self->vMax);
    ApproachValueWithRamp(self->cursor.u, cursorU, g_gameClock.dt, (RampProfile*)&ramp, NULL);
    ApproachValueWithRamp(self->cursor.v, cursorV, g_gameClock.dt, (RampProfile*)&ramp, NULL);
    SetCursorCoords(&self->cursor, cursorU, cursorV);
}

extern const char D_0024D278[8] = ".Kanji.";

LINKER_REMNANT(func_001B5B48);

// Maps an ASCII character (0x20 to 0x7E) to its 16-bit code in the font's character table:
// digits, upper case and lower case letters by a range base, punctuation by a table lookup; any
// other character gives 0.
u16 MapCharToCode(u8 ch)
{
    // For punctuation, 1 + the digits and letters that come before its run in ASCII (so
    // ch - 0x20 - (punctuationSkip - 1) is its index in g_sjisCharTable); 0 for a range.
    s32 punctuationSkip = 0;
    s32 rangeIndex;
    if (ch >= ' ' && ch < '0') {
        punctuationSkip = 1;
    } else if (ch >= '0' && ch <= '9') {
        rangeIndex = 0;
    } else if (ch >= ':' && ch < 'A') {
        punctuationSkip = 1 + 10;
    } else if (ch >= 'A' && ch <= 'Z') {
        rangeIndex = 1;
    } else if (ch >= '[' && ch < 'a') {
        punctuationSkip = 1 + 10 + 26;
    } else if (ch >= 'a' && ch <= 'z') {
        rangeIndex = 2;
    } else if (ch >= '{' && ch <= '~') {
        punctuationSkip = 1 + 10 + 26 + 26;
    } else {
        return 0;
    }
    // Punctuation from the table, digits and letters from their range's first code.
    u16 code;
    if (punctuationSkip != 0) {
        SjisCharEntry* entry = &g_sjisCharTable[ch - (punctuationSkip + 0x1F)];
        code = entry->code;
    } else {
        code = g_sjisCharRanges[rangeIndex].code + ch - g_sjisCharRanges[rangeIndex].id;
    }
    return code;
}

// Converts a string to 16-bit character codes (MapCharToCode) with the two bytes of each code
// swapped, and a 0 at the end.
void ConvertStringToCharCodes(u8* src, u16* dst)
{
    s32 length = GetStringLength((const char*)src);
    s32 i;
    for (i = 0; i < length; i++) {
        u32 code = MapCharToCode(src[i]);
        u32 lo = (code & 0xFF) << 8;
        u32 hi = (code >> 8) & 0xFF;
        dst[i] = (u16)(hi | lo);
    }
    dst[i] = 0;
}

// Starts the placed object and sets the two-bit field at flag bits 40-41 to 1.
void StartCameraPositionedObject(CameraPositionedObject* self)
{
    StartPlacedObject(self);
    self->flags = (self->flags & ~PLACED_FLAG_GROUP_MODE_MASK) | PLACED_FLAG_GROUP_FORCE_ON;
}

// Updates the object, then moves it to the camera's position, keeping its own height unless it
// follows the camera's.
void MoveObjectToCamera(CameraPositionedObject* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
    Vec4 position = g_camera->position;
    if (self->followHeight == 0) {
        position.z = self->worldPos.z;
    }
    self->desc02()->setPosition(self, &position);
}

// Links count slots of slotSize bytes from the pool's base into a singly linked free list (each
// slot's first word points to the next, the last to 0).
void BuildFreeList(FreeListPool* pool, s32 slotSize, s32 count)
{
    FreeSlot* slot = (FreeSlot*)pool->base;
    pool->size = slotSize;
    pool->head = slot;
    for (s32 i = 1; i < count; i++) {
        FreeSlot* prev = slot;
        slot = (FreeSlot*)(pool->base + i * pool->size);
        prev->next = slot;
    }
    slot->next = NULL;
}

// Allocates count slots of size rounded up to 8 and builds the free list.
void InitSlotPool(FreeListPool* pool, s32 size, s32 count)
{
    s32 stride = (size + 7) & ~7;
    pool->base = (u8*)AllocateFrontMemory(stride * count);
    BuildFreeList(pool, stride, count);
}

// Allocates size*count bytes (plus 0x30 of slack) and builds a free list of count slots, with
// the first slot aligned to 0x40.
void InitAlignedSlotPool(FreeListPool* pool, s32 size, s32 count)
{
    s32 addr = (s32)AllocateFrontMemory(size * count + 0x30);
    pool->base = (u8*)((addr + 0x3F) & -0x40);
    BuildFreeList(pool, size, count);
}

LINKER_REMNANT(func_001B5E98);

// Takes the first slot off the pool's free list, or gives back 0 when it is empty.
void* PopFreeSlot(FreeListPool* pool)
{
    FreeSlot* slot = pool->head;
    if (slot != NULL) {
        pool->head = slot->next;
    }
    return slot;
}

// PopFreeSlot on the pool.
void* TakePoolSlot(FreeListPool* pool)
{
    return PopFreeSlot(pool);
}

// Takes a slot from the pool's free list, zeroed.
void* PopZeroedFreeSlot(FreeListPool* pool)
{
    void* slot = PopFreeSlot(pool);
    FillMemory(slot, 0, pool->size);
    return slot;
}

// Puts a slot back at the head of the pool's free list (nothing for 0).
void PushFreeSlot(FreeListPool* pool, void* slot)
{
    if (slot) {
        ((FreeSlot*)slot)->next = pool->head;
        pool->head = (FreeSlot*)slot;
    }
}

LINKER_REMNANT(func_001B5F48);

// Reads a state graph from a stream: its states (a key and a next target each, targets resolved to
// indexes), its edges (animation flag, the two states, flags and a weight), its property records,
// and the animation object of each edge that has one (created, loaded and started).
void LoadStateGraph(StateGraph* self, BufferedStream* stream)
{
    s32 i;
    s32 j;
    SetListLinkOffset(&self->walkers, offsetof(StateWalker, next));
    // The states, then their next targets turned from keys into indexes.
    self->stateCount = ReadBufferedU8(stream);
    self->states = (StateEntry*)AllocateFrontMemory(self->stateCount * sizeof(StateEntry));
    for (i = 0; i < self->stateCount; i++) {
        StateEntry* state = &self->states[i];
        state->key = ReadBufferedS16(stream);
        state->nextTarget = ReadBufferedS16(stream);
    }
    for (i = 0; i < self->stateCount; i++) {
        StateEntry* state = &self->states[i];
        if (state->nextTarget != -1) {
            state->nextTarget = FindStateEntryIndexOrZero(self, state->nextTarget);
        }
    }
    // The edges; anim holds only whether the edge has an animation until the objects are read.
    self->edgeCount = ReadBufferedU8(stream);
    self->edges = (StateEdge*)AllocateFrontMemory(self->edgeCount * sizeof(StateEdge));
    for (j = 0; j < self->edgeCount; j++) {
        StateEdge* edge = &self->edges[j];
        edge->anim = (Animation*)ReadBufferedS8(stream);
        edge->from = FindStateEntryIndexOrZero(self, ReadBufferedS16(stream));
        edge->to = FindStateEntryIndexOrZero(self, ReadBufferedS16(stream));
        edge->flags = ReadBufferedS32(stream);
        edge->weight = ReadBufferedFloat(stream);
    }
    ReadPropertyRecords(self, stream);
    ReadBufferedS16(stream);
    // The animation object of each edge that has one.
    for (j = 0; j < self->edgeCount; j++) {
        StateEdge* edge = &self->edges[j];
        if (edge->anim != NULL) {
            s32 kind = ReadBufferedS16(stream);
            s32 recordArg1 = ReadBufferedS16(stream);
            s32 recordArg2 = ReadBufferedS16(stream);
            BaseObject* anim = CreateTypedRecord(kind, self->world, self->parent, recordArg1, recordArg2);
            edge->anim = (Animation*)anim;
            anim->desc->load(anim, stream);
            StartAndDetachObject(anim);
        }
    }
}

// Starts the object and, if the graph is armed, queues SpawnInitialStateWalker for it.
void StartStateGraph(StateGraph* self)
{
    StartObject(self);
    if (self->armed != 0) {
        AppendQueuedCall(self->world, (void*)SpawnInitialStateWalker, self, 0, 0);
    }
}

// Finds the object of the first edge that has an animation (by that animation's subjectId, lookup mode
// 4) and creates the graph's first walker for it.
void SpawnInitialStateWalker(StateGraph* self)
{
    Animation* anim = NULL;
    for (s32 i = 0; i < self->edgeCount && anim == NULL; i++) {
        anim = self->edges[i].anim;
    }
    BaseObject* object;
    if (self->edgeCount > 0 && anim != NULL && anim->subjectId != -1) {
        object = FindNearestObjectById(self->world, anim->subjectId, self);
    } else {
        object = NULL;
    }
    CreateStateWalker(self, object, -1, 0);
}

// Creates a walker on a state graph for an object, takes it from the world's pool and lists it,
// optionally places it at the state with key startKey (notifying the change), picks its first edge
// (StartNextStateWalkerEdge) and triggers SCRIPT_EVENT_WALKER_CREATED with the walker.
StateWalker* CreateStateWalker(StateGraph* self, void* object, s32 startKey, s32 playFlags)
{
    StateWalker* walker = (StateWalker*)PopZeroedFreeSlot(&self->world->walkerHandlePool);
    walker->object = (BaseObject*)object;
    walker->vt = &g_stateWalkerMethods;
    walker->playFlags = playFlags;
    walker->speed = 1.0f;
    walker->owner = self;
    walker->nextState = -1;
    AppendToList(&self->world->walkerHandles, walker);

    AppendToList(&self->walkers, walker);
    if (startKey != -1) {
        s32 entry = FindStateEntryIndexOrZero(self, startKey);
        walker->currentState = entry;
        walker->targetState = entry;
        NotifyStateWalkerChange(walker, -1, entry);
    }
    StartNextStateWalkerEdge(walker);
    StateWalker** walkerArg = &walker;
    TriggerScriptEvent(self, SCRIPT_EVENT_WALKER_CREATED, 1, (void*)&walkerArg);
    return walker;
}

// The walker in the graph's list that drives object, or 0.
void* FindStateWalkerForObject(StateGraph* self, void* object)
{
    ListFrame unusedFrame;
    for (StateWalker* node = (StateWalker*)self->walkers.head; node != NULL; node = node->next) {
        if (node->object == object) {
            return node;
        }
    }
    return NULL;
}

// The index of the state with that key in the graph, or -1.
s32 FindStateEntryIndex(StateGraph* self, s32 key)
{
    for (s32 i = 0; i < self->stateCount; i++) {
        if (self->states[i].key == key) {
            return i;
        }
    }
    return -1;
}

// FindStateEntryIndex, but 0 instead of -1 when the key is not there.
s32 FindStateEntryIndexOrZero(void* self, s32 key)
{
    s32 index = FindStateEntryIndex((StateGraph*)self, key);
    return index < 0 ? 0 : index;
}

// The key of state number index of the graph.
u32 GetStateEntryKey(StateGraph* self, s32 index)
{
    return self->states[index].key;
}

// Tears a walker down: stops its animation player, releases its call records, takes it out of
// the graph's and the world's lists, returns its slot to the pool and triggers
// SCRIPT_EVENT_WALKER_DESTROYED on the graph.
void DestroyStateWalker(StateWalker* self)
{
    StateGraph* owner = self->owner;
    if (self->player != NULL) {
        StopAnimationPlayer(self->player);
        self->player = NULL;
    }
    ReleaseCallRecords(self->owner->world, self->calls);
    self->calls = NULL;
    RemoveFromList(&self->owner->walkers, self);
    RemoveFromList(&self->owner->world->walkerHandles, self);
    PushFreeSlot(&self->owner->world->walkerHandlePool, self);
    TriggerScriptEvent(owner, SCRIPT_EVENT_WALKER_DESTROYED, 0, NULL);
}

// Sets the state the walker is heading for (by key, -1 for none); when that is a change it
// commits the current edge at once if that edge may be cut short, stopping its player, and
// starts the next edge if no player runs.
void SetStateWalkerTarget(StateWalker* self, s32 key)
{
    s32 target;
    if (key != -1) {
        target = FindStateEntryIndexOrZero(self->owner, key);
    } else {
        target = -1;
    }
    if (target != self->targetState) {
        self->targetState = target;
        StateEdge* edge = self->edge;
        if (edge != NULL && (edge->flags & STATE_EDGE_FLAG_CUT_SHORT)) {
            CommitStateWalkerArrival(self);
            StopAnimationPlayer(self->player);
            self->player = NULL;
        }
        if (self->player == NULL) {
            StartNextStateWalkerEdge(self);
        }
    }
}

// Gives through *out the key of the state the walker is heading for, or -1.
void GetStateWalkerTargetKey(StateWalker* self, s32* out)
{
    s32 entry = self->targetState;
    s32 key;
    if (entry >= 0) {
        key = self->owner->states[entry].key;
    } else {
        key = -1;
    }
    *out = key;
}

// Gives through *out the key of the state the walker is in, or -1.
void GetStateWalkerCurrentKey(StateWalker* self, s32* out)
{
    s32 entry = self->currentState;
    s32 key;
    if (entry >= 0) {
        key = self->owner->states[entry].key;
    } else {
        key = -1;
    }
    *out = key;
}

// Gives through *out the key of the state the walker is moving to along its current edge, or
// -1.
void GetStateWalkerNextKey(StateWalker* self, s32* out)
{
    s32 key;
    if (self->nextState >= 0) {
        key = self->owner->states[self->nextState].key;
    } else {
        key = -1;
    }
    *out = key;
}

// Sets the walker's speed and passes it on to its animation player if one is playing.
void SetStateWalkerSpeed(StateWalker* self, f32 speed)
{
    self->speed = speed;
    if (self->player != NULL) {
        SetAnimationPlayerSpeed(self->player, speed);
    }
}

// Moves the walker at once to the state with that key (notifying the change), then starts its
// next edge; nothing happens when it is already there and heading there or nowhere.
void TeleportStateWalker(StateWalker* self, s32 key)
{
    s32 entry = FindStateEntryIndexOrZero(self->owner, key);
    if (self->currentState == entry) {
        s32 target = self->targetState;
        if (target == entry || target == -1) {
            return;
        }
    }
    NotifyStateWalkerChange(self, self->currentState, entry);
    self->targetState = entry;
    self->currentState = entry;
    self->nextState = -1;
    StartNextStateWalkerEdge(self);
}

// Moves a state walker toward its target state (whenever it arrives somewhere or gets a new
// target): a breadth-first search over the edges (two-way edges both ways) gives the step count,
// then the path is walked choosing at random by weight among the edges on shortest paths. Edges
// without an animation are taken at once, the first one with an animation is started as the
// walker's animation; with no path the target becomes -1 and the walker stops. The listeners
// hear OBJECT_NOTIFY_WALKER_EDGE_STARTED either way.
void StartNextStateWalkerEdge(StateWalker* self)
{
    StateGraph* graph = self->owner;
    PushBackMemoryMark();
    // At the target already: go on to the state's next target.
    if (self->targetState == self->currentState)
    {
        self->targetState = graph->states[self->targetState].nextTarget;
    }
    s32 target = self->targetState;
    if (target == -1)
    {
        goto fail;
    }
    {
        // Breadth-first: each state's distance in steps from the current one, until the target is
        // reached; a loop edge at the current state counts as one step.
        s32 current = self->currentState;
        s32* distance = (s32*)AllocateBackMemory(graph->stateCount * sizeof(s32));
        s32 i;
        s32 j;
        StateEdge* edge;
        for (i = 0; i < graph->stateCount; i++)
        {
            distance[i] = (i == current) ? 0 : -1;
        }
        s32 level = 1;
        for (;;)
        {
            s32 changed = 0;
            for (j = 0; j < graph->edgeCount; j++)
            {
                edge = &graph->edges[j];
                if (distance[edge->from] == level - 1 && distance[edge->to] < 0)
                {
                    distance[edge->to] = level;
                    changed = 1;
                }
                if ((edge->flags & STATE_EDGE_FLAG_TWO_WAY) && distance[edge->to] == level - 1 && distance[edge->from] < 0)
                {
                    distance[edge->from] = level;
                    changed = 1;
                }
            }
            if (level == 1)
            {
                for (j = 0; j < graph->edgeCount; j++)
                {
                    edge = &graph->edges[j];
                    if (edge->from == current && edge->to == current)
                    {
                        distance[current] = 1;
                        changed = 1;
                    }
                }
            }
            if (!changed)
            {
                break;
            }
            if (distance[target] > 0)
            {
                break;
            }
            level++;
        }
        if (distance[target] < 0)
        {
            self->targetState = -1;
            goto fail;
        }
        // Keep only the target at the final distance, then number back from the target the
        // states that lie on a shortest path to it.
        for (i = 0; i < graph->stateCount; i++)
        {
            if (i != target && distance[i] == level)
            {
                distance[i] = -1;
            }
        }
        for (s32 step = level; step > 1; step--)
        {
            level++;
            for (j = 0; j < graph->edgeCount; j++)
            {
                edge = &graph->edges[j];
                if (distance[edge->to] == level - 1 && distance[edge->from] == step - 1)
                {
                    distance[edge->from] = level;
                }
                if ((edge->flags & STATE_EDGE_FLAG_TWO_WAY) && distance[edge->from] == level - 1 && distance[edge->to] == step - 1)
                {
                    distance[edge->to] = level;
                }
            }
        }
        // Step along shortest paths, picking among the candidate edges at random by weight; edges
        // without an animation are taken at once.
        StateEdge** candidates = (StateEdge**)AllocateBackMemory(graph->edgeCount * sizeof(StateEdge*));
        StateEdge* chosen;
        for (;;)
        {
            s32 candidateCount = 0;
            for (j = 0; j < graph->edgeCount; j++)
            {
                StateEdge* candidate = &graph->edges[j];
                if (distance[candidate->to] == level && candidate->from == current)
                {
                    candidates[candidateCount++] = candidate;
                }
                else if ((candidate->flags & STATE_EDGE_FLAG_TWO_WAY) && distance[candidate->from] == level && candidate->to == current)
                {
                    candidates[candidateCount++] = candidate;
                }
            }
            f32 totalWeight = 0.0f;
            for (i = 0; i < candidateCount; i++)
            {
                totalWeight += candidates[i]->weight;
            }
            f32 pick = RandomFloatInRange(0.0f, totalWeight);
            for (i = 0; i < candidateCount; i++)
            {
                pick -= candidates[i]->weight;
                if (pick < 0.0f)
                {
                    break;
                }
            }
            chosen = candidates[i];
            if (chosen->anim != NULL)
            {
                break;
            }
            if (chosen->from == current)
            {
                NotifyStateWalkerChange(self, self->currentState, chosen->to);
                self->currentState = current = chosen->to;
            }
            else
            {
                NotifyStateWalkerChange(self, self->currentState, chosen->from);
                self->currentState = current = chosen->from;
            }
            if (current == target)
            {
                StartNextStateWalkerEdge(self);
                PopBackMemoryMark();
                return;
            }
            level--;
        }
        // Play the chosen edge's animation, forwards or backwards by the direction it is taken in.
        {
            f32 startTime;
            f32 rate;
            if (chosen->from == current)
            {
                self->nextState = chosen->to;
                startTime = 0.0f;
                rate = self->speed;
            }
            else
            {
                self->nextState = chosen->from;
                rate = -self->speed;
                startTime = chosen->anim->length;
            }
            AnimationPlayer* oldPlayer = self->player;
            self->edge = chosen;
            self->player = NULL;
            if (chosen->anim != NULL)
            {
                CreateAnimationPlayerWithoutPresetTargets(chosen->anim, self->object, startTime, rate, self->playFlags, &self->player);
                if (self->player != NULL)
                {
                    AddAnimationPlayerCallback(self->player, (void*)HandleStateWalkerTrackEnd, self);
                }
            }
            if (oldPlayer != NULL)
            {
                ApplyListedPoseSources(oldPlayer, 0);
                StopAnimationPlayer(oldPlayer);
            }
            goto done;
        }
    }
fail:
    self->edge = NULL;
    if (self->player != NULL)
    {
        ApplyListedPoseSources(self->player, 0);
        StopAnimationPlayer(self->player);
        self->player = NULL;
    }
done:
    PopBackMemoryMark();
    CallStateWalkerListeners(self, OBJECT_NOTIFY_WALKER_EDGE_STARTED, self);
}

// Notifies the change from the current to the next state and makes the next state the current
// one.
void CommitStateWalkerArrival(StateWalker* self)
{
    NotifyStateWalkerChange(self, self->currentState, self->nextState);
    self->currentState = self->nextState;
    self->nextState = -1;
}

// Callback on the walker's animation player: when its own player reaches the end of the edge's
// animation, commits the arrival and starts the next edge.
void HandleStateWalkerTrackEnd(StateWalker* self, s32 code, AnimationPlayer* player)
{
    if (code == OBJECT_NOTIFY_ANIMATION_ENDED && player == self->player) {
        CommitStateWalkerArrival(self);
        StartNextStateWalkerEdge(self);
    }
}

// Moves the walker's animation forward by dt seconds: finished edges are committed and the next
// edge started, until the time is used up inside one edge.
void AdvanceStateWalkerTime(StateWalker* self, f32 dt)
{
    AnimationPlayer* player;
    while ((player = self->player) != NULL) {
        f32 edgeTimeLeft = player->anim->length - player->time;
        if (dt < edgeTimeLeft) {
            SeekAnimationPlayer(player, ANIM_SEEK_RELATIVE, dt, 1.0f);
            break;
        }
        dt = dt - edgeTimeLeft;
        CommitStateWalkerArrival(self);
        StartNextStateWalkerEdge(self);
    }
}

// Sends a message (kind, payload) to the walker's object and to each queued call on the walker's list.
void CallStateWalkerListeners(StateWalker* self, s32 kind, void* payload)
{
    BaseObject* object = self->object;
    if (object != NULL) {
        object->desc->sendNotification(object, kind, payload);
    }
    // Each call's next link is read before the call, which may take the call off the list.
    QueuedCall* link = self->calls;
    while (link != NULL) {
        void* listener = link->arg;
        void (*notify)(void* arg, s32 kind, void* payload) = link->notify;
        link = link->next;
        notify(listener, kind, payload);
    }
}

// Adds a listener for the walker's messages to its call list (AddCallbackNode on the world).
void AddStateWalkerListener(StateWalker* self, PlacedObject** listener)
{
    AddCallbackNode(self->owner->world, (ObjectCallback**)&self->calls, (void*)(*listener)->activeRootLink.prev, listener);
}

// Triggers SCRIPT_EVENT_STATE_CHANGED on the graph with the walker and the keys of the two states (-1 for
// none) it is moving between.
void NotifyStateWalkerChange(StateWalker* self, s32 from, s32 to)
{
    void* args[3];
    s32 fromKey;
    s32 toKey;
    if (from >= 0) {
        fromKey = self->owner->states[from].key;
    } else {
        fromKey = -1;
    }
    if (to >= 0) {
        toKey = self->owner->states[to].key;
    } else {
        toKey = -1;
    }
    args[0] = &self;
    args[1] = &fromKey;
    args[2] = &toKey;
    TriggerScriptEvent(self->owner, SCRIPT_EVENT_STATE_CHANGED, 3, args);
}
