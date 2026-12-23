// SPDX-License-Identifier: CC0-1.0
// The state graphs and their walkers (state_walker.h), and before them the eye animator, the
// conversion of text to Shift-JIS, the sky dome and the pools of fixed-size slots.
#include "common.h"
#include "transform_object.h"
#include "shapes.h"
#include "material.h"
#include "list_iter.h"
#include "state_graph.h"
#include "sky_dome.h"
#include "world.h"
#include "pose_source.h"
#include "state_walker.h"
#include "animation.h"
#include "queued_call.h"
#include "ramp_profile.h"
#include "camera.h"
#include "placed_object.h"
#include "base_object.h"
#include "vu0.h"
#include "game_clock.h"
#include "object_finder.h"
#include "point2.h"
#include "model_part_request.h"
#include "scalar_math.h"
#include "functions/material.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/placed_object.h"
#include "functions/placed_object_model.h"
#include "functions/object_list.h"
#include "functions/state_walker.h"
#include "functions/text_format.h"
#include "functions/math_helpers.h"
#include "functions/heap.h"
#include "functions/pose_source.h"
#include "functions/world.h"
#include "functions/camera.h"
#include "functions/class_descriptors.h"
#include "functions/effect_spawner.h"
#include "functions/game_clock.h"
#include "functions/memory_move.h"
#include "functions/memory_set.h"

// A Shift-JIS code and the ASCII character it stands for.
struct ShiftJisCharacter {
    u16 code;
    u16 ascii;
};

// StripPoint::flags: no triangle of the strip ends at this point.
#define STRIP_POINT_FLAG_NO_TRIANGLE 0x8000

// StateEdge::flags.
#define STATE_EDGE_FLAG_TWO_WAY 0x1     // can be walked from its end to its start too, its animation backwards
#define STATE_EDGE_FLAG_CUT_SHORT 0x2   // a new target ends it at once (SetStateWalkerTarget)

// The corners of a strip's triangle in winding order, and for each of its edges the corner across
// from it, for the even and the odd triangles of the strip.
s32 g_stripCornersEven[] = { 0, 1, 2, 0 };
s32 g_stripOppositeCornerEven[] = { 2, 0, 1, 0 };
s32 g_stripCornersOdd[] = { 0, 2, 1, 0 };
s32 g_stripOppositeCornerOdd[] = { 1, 0, 2, 0 };
// The punctuation, in ASCII order, and the first digit, capital and small letter.
ShiftJisCharacter g_shiftJisPunctuation[] = {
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
ShiftJisCharacter g_shiftJisRanges[] = {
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

// Drops the first of three entries: the other two move down.
template <class T>
static inline void DropFirst(T* window)
{
    MoveMemory(window, window + 1, 2 * sizeof(T));
}

// Turns an eye toward its object's gaze target: moves the cursor to the texture coordinates of the point where the
// segment from the gaze target to the eye's center crosses the eye's strip, flipped, offset and clamped.
// Bug: with no triangle crossed the coordinates are never set.
void AimEyeAnimator(EyeAnimator* self, PlacedObject* obj, ModelPartRequest* drawn)
{
    if (!self->cursor.material || drawn->callback != DrawModelPart) {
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
    BaseObject* end = obj->linkRecord->gazeTarget;
    TransformPointBetweenFrames(end->parent, obj, &((TransformObject*)end)->pos, &segmentStart);
    end = obj->linkRecord->eyeCenter;
    TransformPointBetweenFrames(end->parent, obj, &((TransformObject*)end)->pos, &segmentEnd);
    // Walk the strip's triangles, each made of the last three points, until one is crossed.
    CopyVec3((Vec3*)&tri[1], (Vec3*)&self->points[0]);
    CopyVec3((Vec3*)&tri[2], (Vec3*)&self->points[1]);
    CopyVec2(&uv[1], (Point2*)&self->coords[0]);
    CopyVec2(&uv[2], (Point2*)&self->coords[1]);
    for (s32 i = 2; i < self->count; i++) {
        s32* corners;
        s32* opposite;
        if (i & 1) {
            corners = g_stripCornersOdd;
            opposite = g_stripOppositeCornerOdd;
        } else {
            corners = g_stripCornersEven;
            opposite = g_stripOppositeCornerEven;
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
            Vu0::Q(edge[j]) = Vu0::Sub(Vu0::Q(tri[corners[(j + 1) % 3]]), Vu0::Q(tri[corners[j]]));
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
        f32 d0 = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Vec::Of(normal), Vu0::Vec::Of(tri[0])));
        f32 dEnd = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Vec::Of(normal), Vu0::Vec::Of(segmentEnd))) - d0;
        f32 dStart = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Vec::Of(normal), Vu0::Vec::Of(segmentStart))) - d0;
        if (dEnd >= 0.0f && dStart >= 0.0f) {
            continue;
        }
        if (dEnd < 0.0f && dStart < 0.0f) {
            continue;
        }
        // Where the segment crosses the plane, and that point's strip coordinates from its
        // distances to the edges; it is inside when it is behind all three.
        f32 fraction = dEnd / (dEnd - dStart);
        Vu0::Q(crossing) = Vu0::Add(Vu0::MulX(Vu0::Vec::Of(segmentEnd), Vu0::Vec::Scalar(1.0f - fraction)),
                                    Vu0::MulX(Vu0::Vec::Of(segmentStart), Vu0::Vec::Scalar(fraction))).q;
        f32 sumU = 0.0f;
        f32 sumV = 0.0f;
        for (j = 0; j < 3; j++) {
            Vec4 edgeNormal;
            Vu0::Vec e = Vu0::Cross(Vu0::Vec::Of(edge[j]), Vu0::Vec::Of(normal));
            Vu0::Q(edgeNormal) = Vu0::DivX(e, Vu0::Length(e)).q;
            f32 dEdge = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(edgeNormal), Vu0::Vec::Of(tri[corners[j]])));
            f32 dCrossing = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(edgeNormal), Vu0::Vec::Of(crossing))) - dEdge;
            if (dCrossing > 0.0f) {
                break;
            }
            // The share of the opposite corner: the crossing's distance to this edge over the corner's.
            f32 weight = dCrossing / (Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(edgeNormal),
                                                            Vu0::Vec::Of(tri[opposite[j]]))) - dEdge);
            sumU += weight * uv[opposite[j]].x;
            sumV += weight * uv[opposite[j]].y;
        }
        if (j >= 3) {
            hitU = sumU;
            hitV = sumV;
            break;
        }
    }
    // Bug: the eased values are dropped, so the cursor jumps to its new place.
    RampProfileHead ramp = { 1.0f, 0.1f, 0.1f };
    f32 flippedU = 1.0f - hitU;
    f32 flippedV = 1.0f - hitV;
    f32 cursorU = ClampBetween(flippedU - self->uOrigin, self->uMin, self->uMax);
    f32 cursorV = ClampBetween(flippedV - self->vOrigin, self->vMin, self->vMax);
    ApproachValueWithRamp(self->cursor.u, cursorU, g_gameClock.dt, &ramp, NULL);
    ApproachValueWithRamp(self->cursor.v, cursorV, g_gameClock.dt, &ramp, NULL);
    SetCursorCoords(&self->cursor, cursorU, cursorV);
}

extern const char g_unusedKanjiTag[] = ".Kanji.";

// Returns the Shift-JIS code of a printable ASCII character, or 0 for any other.
u16 MapAsciiToShiftJis(u8 ch)
{
    // For punctuation, 1 + the digits and letters that come before its run in ASCII (so
    // ch - 0x20 - (punctuationSkip - 1) is its index in g_shiftJisPunctuation); 0 for a range.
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
        ShiftJisCharacter* entry = &g_shiftJisPunctuation[ch - (punctuationSkip + 0x1F)];
        code = entry->code;
    } else {
        code = g_shiftJisRanges[rangeIndex].code + ch - g_shiftJisRanges[rangeIndex].ascii;
    }
    return code;
}

// Converts a string to Shift-JIS, each code's high byte first, with a 0 at the end.
void ConvertStringToShiftJis(const char* src, u16* dst)
{
    s32 length = GetStringLength(src);
    s32 i;
    for (i = 0; i < length; i++) {
        u32 code = MapAsciiToShiftJis(src[i]);
        u32 lo = (code & 0xFF) << 8;
        u32 hi = (code >> 8) & 0xFF;
        dst[i] = (u16)(hi | lo);
    }
    dst[i] = 0;
}

// Starts the sky dome with its group always on, wherever the camera is.
void StartSkyDome(SkyDome* self)
{
    StartPlacedObject(self);
    self->flags = (self->flags & ~PLACED_FLAG_GROUP_MODE_MASK) | PLACED_FLAG_GROUP_FORCE_ON;
}

// Keeps the sky dome around the camera, at its own height unless it follows the camera's.
void UpdateSkyDome(SkyDome* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
    Vec4 position = g_camera->position;
    if (self->followHeight == 0) {
        position.z = self->worldPos.z;
    }
    self->descriptor()->setPosition(self, &position);
}

// Links count slots of slotSize bytes from the pool's base into its free list.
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

#define ALIGNED_POOL_ALIGNMENT 64           // a cache line; front memory comes aligned to 16

// Allocates a pool whose first slot starts on a cache line, for records of a multiple of that size.
void InitAlignedSlotPool(FreeListPool* pool, s32 size, s32 count)
{
    s32 block = (s32)AllocateFrontMemory(size * count + ALIGNED_POOL_ALIGNMENT - 16);
    pool->base = (u8*)((block + ALIGNED_POOL_ALIGNMENT - 1) & -ALIGNED_POOL_ALIGNMENT);
    BuildFreeList(pool, size, count);
}

// Takes the first slot off the pool's free list. Returns null when the list is empty.
void* PopFreeSlot(FreeListPool* pool)
{
    FreeSlot* slot = pool->head;
    if (slot) {
        pool->head = slot->next;
    }
    return slot;
}

// Takes a slot from the pool. Returns null when the pool is empty.
void* TakePoolSlot(FreeListPool* pool)
{
    return PopFreeSlot(pool);
}

// Takes a slot from the pool's free list, zeroed.
// Bug: with an empty pool it zeroes the memory at address 0 instead.
void* PopZeroedFreeSlot(FreeListPool* pool)
{
    void* slot = PopFreeSlot(pool);
    FillMemory(slot, 0, pool->size);
    return slot;
}

// Puts a slot back at the head of the pool's free list; does nothing for null.
void PushFreeSlot(FreeListPool* pool, void* slot)
{
    if (slot) {
        ((FreeSlot*)slot)->next = pool->head;
        pool->head = (FreeSlot*)slot;
    }
}

// Reads a state graph: its states, its edges, its property records and the animation object of each
// edge that has one.
void LoadStateGraph(StateGraph* self, BufferedStream* stream)
{
    s32 j;
    SetListLinkOffset(&self->walkers, offsetof(StateWalker, next));
    // The states, then their next targets turned from keys into indexes.
    self->stateCount = ReadStreamU8(stream);
    self->states = (GraphState*)AllocateFrontMemory(self->stateCount * sizeof(GraphState));
    for (s32 i = 0; i < self->stateCount; i++) {
        GraphState* state = &self->states[i];
        state->key = ReadStreamS16(stream);
        state->nextTarget = ReadStreamS16(stream);
    }
    for (s32 i = 0; i < self->stateCount; i++) {
        GraphState* state = &self->states[i];
        if (state->nextTarget != STATE_WALKER_KEY_NONE) {
            state->nextTarget = FindGraphStateIndexOrZero(self, state->nextTarget);
        }
    }
    // The edges; anim holds only whether the edge has an animation until the objects are read.
    self->edgeCount = ReadStreamU8(stream);
    self->edges = (StateEdge*)AllocateFrontMemory(self->edgeCount * sizeof(StateEdge));
    for (j = 0; j < self->edgeCount; j++) {
        StateEdge* edge = &self->edges[j];
        edge->anim = (Animation*)ReadStreamS8(stream);
        edge->from = FindGraphStateIndexOrZero(self, ReadStreamS16(stream));
        edge->to = FindGraphStateIndexOrZero(self, ReadStreamS16(stream));
        edge->flags = ReadStreamS32(stream);
        edge->weight = ReadStreamFloat(stream);
    }
    ReadPropertyRecords(self, stream);
    ReadStreamS16(stream);
    // The animation object of each edge that has one.
    for (j = 0; j < self->edgeCount; j++) {
        StateEdge* edge = &self->edges[j];
        if (edge->anim) {
            s32 classId = ReadStreamS16(stream);
            s32 id = ReadStreamS16(stream);
            s32 scriptEntry = ReadStreamS16(stream);
            BaseObject* anim = CreateObject(classId, self->world, self->parent, id, scriptEntry);
            edge->anim = (Animation*)anim;
            anim->desc->load(anim, stream);
            StartAndDetachObject(anim);
        }
    }
}

// Starts the graph and, if it makes its first walker itself, queues that.
void StartStateGraph(StateGraph* self)
{
    StartObject(self);
    if (self->createsWalker != 0) {
        AppendQueuedCall(self->world, (QueuedCallFn)CreateInitialStateWalker, self, 0, 0);
    }
}

// Creates the graph's first walker, for the object the graph's first animation is about.
void CreateInitialStateWalker(StateGraph* self)
{
    Animation* anim = NULL;
    for (s32 i = 0; i < self->edgeCount && !anim; i++) {
        anim = self->edges[i].anim;
    }
    BaseObject* object;
    if (self->edgeCount > 0 && anim && anim->subjectId != OBJECT_ID_NONE) {
        object = FindNearestObjectById(self->world, anim->subjectId, self);
    } else {
        object = NULL;
    }
    CreateStateWalker(self, object, STATE_WALKER_KEY_NONE, 0);
}

// Creates a walker on a state graph for an object, in the state with key startKey
// (STATE_WALKER_KEY_NONE for none), and starts its first edge.
StateWalker* CreateStateWalker(StateGraph* self, BaseObject* object, s32 startKey, s32 playFlags)
{
    StateWalker* walker = (StateWalker*)PopZeroedFreeSlot(&self->world->stateWalkerPool);
    walker->object = object;
    walker->desc = &g_stateWalkerClass;
    walker->playFlags = playFlags;
    walker->speed = 1.0f;
    walker->graph = self;
    walker->nextState = -1;
    AppendToList(&self->world->stateWalkers, walker);
    AppendToList(&self->walkers, walker);
    if (startKey != STATE_WALKER_KEY_NONE) {
        s32 state = FindGraphStateIndexOrZero(self, startKey);
        walker->currentState = state;
        walker->targetState = state;
        NotifyStateWalkerChange(walker, -1, state);
    }
    StartNextStateWalkerEdge(walker);
    StateWalker** walkerArg = &walker;
    TriggerScriptEvent(self, SCRIPT_EVENT_WALKER_CREATED, 1, &walkerArg);
    return walker;
}

// Returns the graph's walker that drives object, or null.
StateWalker* FindStateWalkerForObject(StateGraph* self, BaseObject* object)
{
    ListFrame frame;
    for (StateWalker* node = (StateWalker*)self->walkers.head; node; node = node->next) {
        if (node->object == object) {
            return node;
        }
    }
    return NULL;
}

// Returns the index of the graph's state with a key, or -1.
s32 FindGraphStateIndex(StateGraph* self, s32 key)
{
    for (s32 i = 0; i < self->stateCount; i++) {
        if (self->states[i].key == key) {
            return i;
        }
    }
    return -1;
}

// Returns the index of the graph's state with a key, or 0 when there is none.
s32 FindGraphStateIndexOrZero(StateGraph* self, s32 key)
{
    s32 index = FindGraphStateIndex(self, key);
    return index < 0 ? 0 : index;
}

// Returns the key of the graph's state with an index.
u32 GetGraphStateKey(StateGraph* self, s32 index)
{
    return self->states[index].key;
}

// Stops a walker's animation and puts the walker back in the world's pool.
void DestroyStateWalker(StateWalker* self)
{
    StateGraph* graph = self->graph;
    if (self->animationPlayer) {
        StopAnimationPlayer(self->animationPlayer);
        self->animationPlayer = NULL;
    }
    ReleaseCallRecords(self->graph->world, (QueuedCall*)self->listeners);
    self->listeners = NULL;
    RemoveFromList(&self->graph->walkers, self);
    RemoveFromList(&self->graph->world->stateWalkers, self);
    PushFreeSlot(&self->graph->world->stateWalkerPool, self);
    TriggerScriptEvent(graph, SCRIPT_EVENT_WALKER_DESTROYED, 0, NULL);
}

// Sets the state the walker heads for (by key, STATE_WALKER_KEY_NONE for none). It finishes the
// edge it is on first, unless that edge may be cut short.
void SetStateWalkerTarget(StateWalker* self, s32 key)
{
    s32 target;
    if (key != STATE_WALKER_KEY_NONE) {
        target = FindGraphStateIndexOrZero(self->graph, key);
    } else {
        target = -1;
    }
    if (target != self->targetState) {
        self->targetState = target;
        StateEdge* edge = self->edge;
        if (edge && (edge->flags & STATE_EDGE_FLAG_CUT_SHORT)) {
            CommitStateWalkerArrival(self);
            StopAnimationPlayer(self->animationPlayer);
            self->animationPlayer = NULL;
        }
        if (!self->animationPlayer) {
            StartNextStateWalkerEdge(self);
        }
    }
}

// Sets *out to the key of the graph's state with an index, or to STATE_WALKER_KEY_NONE for -1.
static inline void GetStateKeyOrNone(StateWalker* walker, s32 state, s32* out)
{
    if (state >= 0) {
        *out = walker->graph->states[state].key;
    } else {
        *out = STATE_WALKER_KEY_NONE;
    }
}

// Sets *out to the key of the state the walker is heading for, or to STATE_WALKER_KEY_NONE.
void GetStateWalkerTargetKey(StateWalker* self, s32* out)
{
    s32 key;
    GetStateKeyOrNone(self, self->targetState, &key);
    *out = key;
}

// Sets *out to the key of the state the walker is in, or to STATE_WALKER_KEY_NONE.
void GetStateWalkerCurrentKey(StateWalker* self, s32* out)
{
    s32 key;
    GetStateKeyOrNone(self, self->currentState, &key);
    *out = key;
}

// Sets *out to the key of the state the walker is moving to along its current edge, or to
// STATE_WALKER_KEY_NONE.
void GetStateWalkerNextKey(StateWalker* self, s32* out)
{
    s32 key;
    GetStateKeyOrNone(self, self->nextState, &key);
    *out = key;
}

// Sets the speed the walker's animations play at.
// Bug: on an edge walked backward this makes the animation play forward, back to where the walk along the edge
// began, since the speed is not negated.
void SetStateWalkerSpeed(StateWalker* self, f32 speed)
{
    self->speed = speed;
    if (self->animationPlayer) {
        SetAnimationPlayerSpeed(self->animationPlayer, speed);
    }
}

// Puts the walker at once in the state with that key, then starts its next edge; does nothing when
// it is already there and heading nowhere else.
void TeleportStateWalker(StateWalker* self, s32 key)
{
    s32 state = FindGraphStateIndexOrZero(self->graph, key);
    if (self->currentState == state && (self->targetState == state || self->targetState == -1)) {
        return;
    }
    NotifyStateWalkerChange(self, self->currentState, state);
    self->targetState = state;
    self->currentState = state;
    self->nextState = -1;
    StartNextStateWalkerEdge(self);
}

// Starts a state walker on the next edge toward its target state. A breadth-first search over the
// edges (two-way edges both ways) finds the shortest paths, and the walker picks among the edges on
// them at random by weight. It takes edges without an animation at once and stops at the first that
// has one, which then plays. With no path to the target, or no target, it stands still.
void StartNextStateWalkerEdge(StateWalker* self)
{
    StateGraph* graph = self->graph;
    PushBackMemoryMark();
    // At the target already: go on to the state's next target.
    if (self->targetState == self->currentState) {
        self->targetState = graph->states[self->targetState].nextTarget;
    }
    s32 target = self->targetState;
    if (target != -1) {
        // Breadth-first: each state's distance in steps from the current one, until the target is
        // reached; a loop edge at the current state counts as one step.
        s32 current = self->currentState;
        s32* distance = (s32*)AllocateBackMemory(graph->stateCount * sizeof(s32));
        s32 i;
        s32 j;
        StateEdge* edge;
        for (i = 0; i < graph->stateCount; i++) {
            distance[i] = (i == current) ? 0 : -1;
        }
        s32 level = 1;
        for (;;) {
            s32 changed = 0;
            for (j = 0; j < graph->edgeCount; j++) {
                edge = &graph->edges[j];
                if (distance[edge->from] == level - 1 && distance[edge->to] < 0) {
                    distance[edge->to] = level;
                    changed = 1;
                }
                if ((edge->flags & STATE_EDGE_FLAG_TWO_WAY) && distance[edge->to] == level - 1
                    && distance[edge->from] < 0) {
                    distance[edge->from] = level;
                    changed = 1;
                }
            }
            if (level == 1) {
                for (j = 0; j < graph->edgeCount; j++) {
                    edge = &graph->edges[j];
                    if (edge->from == current && edge->to == current) {
                        distance[current] = 1;
                        changed = 1;
                    }
                }
            }
            if (!changed) {
                break;
            }
            if (distance[target] > 0) {
                break;
            }
            level++;
        }
        if (distance[target] < 0) {
            self->targetState = -1;
        } else {
            // Keep only the target at the final distance, then number back from the target the
            // states that lie on a shortest path to it.
            for (i = 0; i < graph->stateCount; i++) {
                if (i != target && distance[i] == level) {
                    distance[i] = -1;
                }
            }
            for (s32 step = level; step > 1; step--) {
                level++;
                for (j = 0; j < graph->edgeCount; j++) {
                    edge = &graph->edges[j];
                    if (distance[edge->to] == level - 1 && distance[edge->from] == step - 1) {
                        distance[edge->from] = level;
                    }
                    if ((edge->flags & STATE_EDGE_FLAG_TWO_WAY) && distance[edge->from] == level - 1
                        && distance[edge->to] == step - 1) {
                        distance[edge->to] = level;
                    }
                }
            }
            // Step along shortest paths, picking among the candidate edges at random by weight;
            // edges without an animation are taken at once.
            StateEdge** candidates = (StateEdge**)AllocateBackMemory(graph->edgeCount * sizeof(StateEdge*));
            StateEdge* chosen;
            for (;;) {
                s32 candidateCount = 0;
                for (j = 0; j < graph->edgeCount; j++) {
                    StateEdge* candidate = &graph->edges[j];
                    if (distance[candidate->to] == level && candidate->from == current) {
                        candidates[candidateCount++] = candidate;
                    } else if ((candidate->flags & STATE_EDGE_FLAG_TWO_WAY)
                        && distance[candidate->from] == level && candidate->to == current) {
                        candidates[candidateCount++] = candidate;
                    }
                }
                f32 totalWeight = 0.0f;
                for (i = 0; i < candidateCount; i++) {
                    totalWeight += candidates[i]->weight;
                }
                // Bug: with weights that are all 0 no edge is picked, and candidates is read past its last one.
                f32 pick = RandomFloatInRange(0.0f, totalWeight);
                for (i = 0; i < candidateCount; i++) {
                    pick -= candidates[i]->weight;
                    if (pick < 0.0f) {
                        break;
                    }
                }
                chosen = candidates[i];
                if (chosen->anim) {
                    break;
                }
                if (chosen->from == current) {
                    NotifyStateWalkerChange(self, self->currentState, chosen->to);
                    self->currentState = current = chosen->to;
                } else {
                    NotifyStateWalkerChange(self, self->currentState, chosen->from);
                    self->currentState = current = chosen->from;
                }
                if (current == target) {
                    StartNextStateWalkerEdge(self);
                    PopBackMemoryMark();
                    return;
                }
                level--;
            }
            // Play the chosen edge's animation, forwards or backwards by the direction it is
            // taken in.
            f32 startTime;
            f32 rate;
            if (chosen->from == current) {
                self->nextState = chosen->to;
                startTime = 0.0f;
                rate = self->speed;
            } else {
                self->nextState = chosen->from;
                rate = -self->speed;
                startTime = chosen->anim->length;
            }
            AnimationPlayer* oldPlayer = self->animationPlayer;
            self->edge = chosen;
            self->animationPlayer = NULL;
            if (chosen->anim) {
                CreateAnimationPlayerForObject(chosen->anim, self->object, startTime, rate,
                                                          self->playFlags, &self->animationPlayer);
                if (self->animationPlayer) {
                    AddAnimationPlayerCallback(self->animationPlayer, (NotificationFn)HandleStateWalkerAnimationEnd, self);
                }
            }
            if (oldPlayer) {
                ApplyAnimationPlayerPoseSources(oldPlayer, 0);
                StopAnimationPlayer(oldPlayer);
            }
            goto done;
        }
    }
    self->edge = NULL;
    if (self->animationPlayer) {
        ApplyAnimationPlayerPoseSources(self->animationPlayer, 0);
        StopAnimationPlayer(self->animationPlayer);
        self->animationPlayer = NULL;
    }
done:
    PopBackMemoryMark();
    CallStateWalkerListeners(self, OBJECT_NOTIFY_WALKER_EDGE_STARTED, self);
}

// Ends the walker's edge: the next state becomes the current one.
void CommitStateWalkerArrival(StateWalker* self)
{
    NotifyStateWalkerChange(self, self->currentState, self->nextState);
    self->currentState = self->nextState;
    self->nextState = -1;
}

// Goes on to the next edge when the animation of the walker's edge ends.
void HandleStateWalkerAnimationEnd(StateWalker* self, s32 kind, AnimationPlayer* player)
{
    if (kind == OBJECT_NOTIFY_ANIMATION_ENDED && player == self->animationPlayer) {
        CommitStateWalkerArrival(self);
        StartNextStateWalkerEdge(self);
    }
}

// Moves the walker forward by dt seconds, over as many edges as that takes.
// Bug: an edge walked backward starts at its animation's end, so it takes no time here.
void AdvanceStateWalkerTime(StateWalker* self, f32 dt)
{
    AnimationPlayer* player;
    while ((player = self->animationPlayer)) {
        f32 edgeTimeLeft = player->anim->length - player->time;
        if (dt < edgeTimeLeft) {
            SeekAnimationPlayer(player, ANIM_SEEK_RELATIVE, dt, 1.0f);
            break;
        }
        dt -= edgeTimeLeft;
        CommitStateWalkerArrival(self);
        StartNextStateWalkerEdge(self);
    }
}

// Sends a notification to the walker's object and to each of its listeners.
void CallStateWalkerListeners(StateWalker* self, s32 kind, void* arg)
{
    BaseObject* object = self->object;
    if (object) {
        object->desc->sendNotification(object, kind, arg);
    }
    // Read the next link before the call: a listener may remove itself.
    ObjectCallback* node = self->listeners;
    while (node) {
        void* ctx = node->ctx;
        NotificationFn fn = node->fn;
        node = node->next;
        fn(ctx, kind, arg);
    }
}

// Adds an object whose notification handler is called with each of the walker's notifications.
void AddStateWalkerListener(StateWalker* self, BaseObject* listener)
{
    AddCallbackNode(self->graph->world, &self->listeners, (NotificationFn)listener->desc->handleNotification, listener);
}

// Tells the graph's script that the walker moves between two states, given by index (-1 for none).
void NotifyStateWalkerChange(StateWalker* self, s32 from, s32 to)
{
    void* args[3];
    s32 fromKey;
    s32 toKey;
    GetStateKeyOrNone(self, from, &fromKey);
    GetStateKeyOrNone(self, to, &toKey);
    args[0] = &self;
    args[1] = &fromKey;
    args[2] = &toKey;
    TriggerScriptEvent(self->graph, SCRIPT_EVENT_STATE_CHANGED, 3, args);
}
