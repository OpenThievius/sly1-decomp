// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "asm_functions.h"
#include "transform_object.h"
#include "shapes.h"
#include "script_value.h"
#include "cursor_animator.h"
#include "switched_collider.h"
#include "agent_state.h"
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
#include "scaling_volume.h"
#include "placed_object.h"
#include "base_object.h"
#include "vu0.h"
#include "game_clock.h"
#include "object_finder.h"
#include "point2.h"
#include "functions/agent.h"
#include "functions/anim_record.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/effect_spawner.h"
#include "functions/flagged_object.h"
#include "functions/game_progress.h"
#include "functions/placed_object.h"
#include "functions/placed_object_model.h"
#include "functions/pooled_object.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/text_format.h"
#include "functions/warp_menu.h"
#include "functions/collider_span.h"
#include "functions/heap.h"
#include "functions/pose_source.h"
#include "functions/world.h"

// A free slot of a world pool (FreeListPool): its first word links the next.
struct FreeSlot { FreeSlot* next; };

// A Shift-JIS code and the character it stands for (MapCharToCode reads the tables).
struct SjisCharEntry { u16 code; u16 id; };

// StripPoint::flags: no triangle of the strip ends at this point.
#define STRIP_POINT_FLAG_NO_TRIANGLE 0x8000

// StateEdge::flags.
#define STATE_EDGE_FLAG_TWO_WAY 0x1   // can be walked from b to a too (its animation backwards)
#define STATE_EDGE_FLAG_CUT_SHORT 0x2 // a new target ends it at once (SetStateWalkerTarget)

// The script events a state graph triggers on itself.
#define STATE_GRAPH_EVENT_STATE_CHANGE 0xE      // a walker moves between two states (keys)
#define STATE_GRAPH_EVENT_WALKER_CREATED 0x11
#define STATE_GRAPH_EVENT_WALKER_DESTROYED 0x12

// The message a state walker sends its listeners when it starts an edge or stops.
#define STATE_WALKER_MESSAGE_EDGE_STARTED 0x14

// The notification an animation player sends when it reaches the end of its animation.
#define ANIMATION_PLAYER_NOTIFY_END 5

// The notification an animation player sends at each clip end [inference]
// (HandleFlashlightGuardNotification).
#define ANIMATION_PLAYER_NOTIFY_CLIP_END 7

// The class of a flashlight guard's beam object (ResolveFlashlightGuardObjects).
#define FLASHLIGHT_BEAM_CLASS 0x60

// The sound level a flashlight guard pushes while its target is near (CanFlashlightGuardSeeTarget).
#define FLASHLIGHT_GUARD_NEAR_SOUND_LEVEL -20

extern const ClassHead g_stateWalkerMethods;
extern u8 g_aimSwitchPoseSourceMethods[];

extern "C" void* FillMemory(void* p, s32 value, s32 size);

// The file's .data, in retail's order.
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
f32 g_flashlightSightPointsAlerted[16] = { 0.0f, 0.0f, -80.0f, 0.0f, 0.0f, 0.0f, 100.0f, 0.0f, 0.0f, -70.0f, 40.0f, 0.0f, 0.0f, 70.0f, 40.0f, 0.0f };
f32 g_flashlightSightPointsCalm[16] = { 0.0f, 0.0f, -20.0f, 0.0f, 0.0f, 0.0f, 70.0f, 0.0f, 0.0f, -30.0f, 30.0f, 0.0f, 0.0f, 30.0f, 30.0f, 0.0f };
f32 g_defaultLookPoint[8] = { 1000.0f, 0.0f, 0.0f, 0.0f, 2.0f, -2.0f, 0.0f, 0.0f };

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

// Slot 4 of the triangle animator (g_triangleAnimatorMethods): where the segment between the
// objects at LinkRecord::second and followed crosses the strip, the strip's coordinates there, offset,
// clamped and eased into the cursor. &self->cursor is written at the call: GCSE makes the entry
// test's self+16 its reaching register, a PRE pseudo numbered by its hash bucket. The edges are
// subtracted as u128 values (no Vec copies), which brings GCSE's table to 183 buckets, where
// self+16 hashes before &tri[2] (docs/toolchain/gcse.md, UpdateTriangleAnimatorCursor).
void UpdateTriangleAnimatorCursor(TriangleAnimator* self, PlacedObject* obj, void** part)
{
    if (self->cursor.record == 0 || *part != (void*)DrawModelPart) {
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
    ApproachValueWithRamp(self->cursor.u, cursorU, g_gameClock.dt, (RampProfile*)&ramp, 0);
    ApproachValueWithRamp(self->cursor.v, cursorV, g_gameClock.dt, (RampProfile*)&ramp, 0);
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
    self->flags = (self->flags & ~(3ULL << 40)) | (1ULL << 40);
}

// Updates the object, then moves it to the camera's position, keeping its own height unless it
// follows the camera's.
void MoveObjectToCamera(CameraPositionedObject* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
    Vec4 position = *(Vec4*)g_camera->position;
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
        slot = (FreeSlot*)((u8*)pool->base + i * pool->size);
        prev->next = slot;
    }
    slot->next = 0;
}

// Allocates count slots of size rounded up to 8 and builds the free list.
void InitSlotPool(FreeListPool* pool, s32 size, s32 count)
{
    s32 stride = (size + 7) & ~7;
    pool->base = AllocateFrontMemory(stride * count);
    BuildFreeList(pool, stride, count);
}

// Allocates size*count bytes (plus 0x30 of slack) and builds a free list of count slots, with
// the first slot aligned to 0x40.
void InitAlignedSlotPool(FreeListPool* pool, s32 size, s32 count)
{
    s32 addr = (s32)AllocateFrontMemory(size * count + 0x30);
    pool->base = (void*)((addr + 0x3F) & -0x40);
    BuildFreeList(pool, size, count);
}

LINKER_REMNANT(func_001B5E98);

// Takes the first slot off the pool's free list, or gives back 0 when it is empty.
void* PopFreeSlot(FreeListPool* pool)
{
    FreeSlot* slot = (FreeSlot*)pool->head;
    if (slot != 0) {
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
        ((FreeSlot*)slot)->next = (FreeSlot*)pool->head;
        pool->head = slot;
    }
}

LINKER_REMNANT(func_001B5F48);

// Reads a state graph from a stream: its states (a key and an extra link each, links resolved to
// indexes), its edges (animation flag, the two states, flags and a weight), its property records,
// and the animation object of each edge that has one (created, loaded and started).
void LoadStateGraph(StateGraph* self, BufferedStream* stream)
{
    s32 i;
    s32 j;
    SetListLinkOffset(&self->walkers, 8);
    // The states, then their extra links turned from keys into indexes.
    self->stateCount = ReadBufferedU8(stream);
    self->states = (StateEntry*)AllocateFrontMemory(self->stateCount * sizeof(StateEntry));
    for (i = 0; i < self->stateCount; i++) {
        StateEntry* state = &self->states[i];
        state->key = ReadBufferedS16(stream);
        state->extra = ReadBufferedS16(stream);
    }
    for (i = 0; i < self->stateCount; i++) {
        StateEntry* state = &self->states[i];
        if (state->extra != -1) {
            state->extra = FindStateEntryIndexOrZero(self, state->extra);
        }
    }
    // The edges; anim holds only whether the edge has an animation until the objects are read.
    self->edgeCount = ReadBufferedU8(stream);
    self->edges = (StateEdge*)AllocateFrontMemory(self->edgeCount * sizeof(StateEdge));
    for (j = 0; j < self->edgeCount; j++) {
        StateEdge* edge = &self->edges[j];
        edge->anim = (Animation*)ReadBufferedS8(stream);
        edge->a = FindStateEntryIndexOrZero(self, ReadBufferedS16(stream));
        edge->b = FindStateEntryIndexOrZero(self, ReadBufferedS16(stream));
        edge->flags = ReadBufferedS32(stream);
        edge->weight = ReadBufferedFloat(stream);
    }
    ReadPropertyRecords(self, stream);
    ReadBufferedS16(stream);
    // The animation object of each edge that has one.
    for (j = 0; j < self->edgeCount; j++) {
        StateEdge* edge = &self->edges[j];
        if (edge->anim != 0) {
            s32 kind = ReadBufferedS16(stream);
            s32 recordArg1 = ReadBufferedS16(stream);
            s32 recordArg2 = ReadBufferedS16(stream);
            BaseObject* anim = CreateTypedRecord(kind, self->world, self->parent, recordArg1, recordArg2);
            edge->anim = (Animation*)anim;
            anim->desc->load(anim, stream);
            ResolveAndStartObject(anim);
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

// Finds the object of the first edge that has an animation (by that animation's id, lookup mode
// 4) and creates the graph's first walker for it.
void SpawnInitialStateWalker(StateGraph* self)
{
    Animation* anim = 0;
    for (s32 i = 0; i < self->edgeCount && anim == 0; i++) {
        anim = self->edges[i].anim;
    }
    BaseObject* object;
    // The edge count is tested again here: retail does (dropping the test changes the code).
    if (self->edgeCount > 0 && anim != 0 && anim->id != -1) {
        object = FindFirstObjectByIdMode4(self->world, anim->id, self);
    } else {
        object = 0;
    }
    CreateStateWalker(self, (void*)object, -1, 0);
}

// Creates a walker on a state graph for an object, takes it from the world's pool and lists it,
// optionally places it at the state with key startKey (notifying the change), picks its first edge
// (StartNextStateWalkerEdge) and triggers script event 0x11 with the walker.
StateWalker* CreateStateWalker(StateGraph* self, void* object, s32 startKey, s32 playerFlags)
{
    StateWalker* walker = (StateWalker*)PopZeroedFreeSlot(&self->world->walkerHandlePool);
    walker->object = object;
    walker->vt = (void*)&g_stateWalkerMethods;
    walker->playerFlags = playerFlags;
    walker->speed = 1.0f;
    walker->owner = self;
    walker->nextEntry = -1;
    AppendToList(&self->world->walkerHandles, walker);

    AppendToList(&self->walkers, walker);
    if (startKey != -1) {
        s32 entry = FindStateEntryIndexOrZero(self, startKey);
        walker->currentEntry = entry;
        walker->index = entry;
        NotifyStateWalkerChange(walker, -1, entry);
    }
    StartNextStateWalkerEdge(walker);
    StateWalker** walkerArg = &walker;
    TriggerScriptEvent(self, STATE_GRAPH_EVENT_WALKER_CREATED, 1, (void*)&walkerArg);
    return walker;
}

// The walker in the graph's list that drives object, or 0.
void* FindListNodeByKey(StateGraph* self, void* object)
{
    ListFrame unusedFrame; // never used, but retail's stack frame keeps room for it (dropping it changes the frame)
    for (StateWalker* node = (StateWalker*)self->walkers.head; node != 0; node = node->next) {
        if (node->object == object) {
            return node;
        }
    }
    return 0;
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
// the graph's and the world's lists, returns its slot to the pool and triggers script event
// 0x12 on the graph.
void DestroyStateWalker(StateWalker* self)
{
    StateGraph* owner = self->owner;
    if (self->player != 0) {
        StopAnimationPlayer(self->player);
        self->player = 0;
    }
    ReleaseCallRecords(self->owner->world, (EffectEndHook*)self->calls);
    self->calls = 0;
    RemoveFromList(&self->owner->walkers, self);
    RemoveFromList(&self->owner->world->walkerHandles, self);
    PushFreeSlot(&self->owner->world->walkerHandlePool, self);
    TriggerScriptEvent(owner, STATE_GRAPH_EVENT_WALKER_DESTROYED, 0, 0);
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
    if (target != self->index) {
        self->index = target;
        StateEdge* edge = self->edge;
        if (edge != 0 && (edge->flags & STATE_EDGE_FLAG_CUT_SHORT)) {
            CommitStateWalkerArrival(self);
            StopAnimationPlayer(self->player);
            self->player = 0;
        }
        if (self->player == 0) {
            StartNextStateWalkerEdge(self);
        }
    }
}

// Gives through *out the key of the state the walker is heading for, or -1.
void GetStateWalkerTargetKey(StateWalker* self, s32* out)
{
    s32 entry = self->index;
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
    s32 entry = self->currentEntry;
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
    if (self->nextEntry >= 0) {
        key = self->owner->states[self->nextEntry].key;
    } else {
        key = -1;
    }
    *out = key;
}

// Sets the walker's speed and passes it on to its animation player if one is playing.
void SetStateWalkerSpeed(StateWalker* self, f32 speed)
{
    self->speed = speed;
    if (self->player != 0) {
        SetAnimationPlayerSpeed(self->player, speed);
    }
}

// Moves the walker at once to the state with that key (notifying the change), then starts its
// next edge; nothing happens when it is already there and heading there or nowhere.
void TeleportStateWalker(StateWalker* self, s32 key)
{
    s32 entry = FindStateEntryIndexOrZero(self->owner, key);
    if (self->currentEntry == entry) {
        s32 target = self->index;
        if (target == entry || target == -1) {
            return;
        }
    }
    NotifyStateWalkerChange(self, self->currentEntry, entry);
    self->index = entry;
    self->currentEntry = entry;
    self->nextEntry = -1;
    StartNextStateWalkerEdge(self);
}

// Moves a state walker toward its target state (whenever it arrives somewhere or gets a new
// target): a breadth-first search over the edges (two-way edges both ways) gives the step count,
// then the path is walked choosing at random by weight among the edges on shortest paths. Edges
// without an animation are taken at once, the first one with an animation is started as the
// walker's animation; with no path the target becomes -1 and the walker stops. The listeners
// hear STATE_WALKER_MESSAGE_EDGE_STARTED either way. The two shared tails stay labels: an
// if/else nesting with the tail written twice, and inline helpers for each tail, both give
// 1500+ bytes against retail's 1476.
void StartNextStateWalkerEdge(StateWalker* self)
{
    StateGraph* graph = self->owner;
    PushBackMemoryMark();
    // At the target already: take the state's extra link as the next target.
    if (self->index == self->currentEntry)
    {
        self->index = graph->states[self->index].extra;
    }
    s32 target = self->index;
    if (target == -1)
    {
        goto fail;
    }
    {
        // Breadth-first: each state's distance in steps from the current one, until the target is
        // reached; a loop edge at the current state counts as one step.
        s32 current = self->currentEntry;
        s32* distance = (s32*)AllocateBackMemory(graph->stateCount * 4);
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
                if (distance[edge->a] == level - 1 && distance[edge->b] < 0)
                {
                    distance[edge->b] = level;
                    changed = 1;
                }
                if ((edge->flags & STATE_EDGE_FLAG_TWO_WAY) && distance[edge->b] == level - 1 && distance[edge->a] < 0)
                {
                    distance[edge->a] = level;
                    changed = 1;
                }
            }
            if (level == 1)
            {
                for (j = 0; j < graph->edgeCount; j++)
                {
                    edge = &graph->edges[j];
                    if (edge->a == current && edge->b == current)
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
            self->index = -1;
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
                if (distance[edge->b] == level - 1 && distance[edge->a] == step - 1)
                {
                    distance[edge->a] = level;
                }
                if ((edge->flags & STATE_EDGE_FLAG_TWO_WAY) && distance[edge->a] == level - 1 && distance[edge->b] == step - 1)
                {
                    distance[edge->b] = level;
                }
            }
        }
        // Step along shortest paths, picking among the candidate edges at random by weight; edges
        // without an animation are taken at once.
        StateEdge** candidates = (StateEdge**)AllocateBackMemory(graph->edgeCount * 4);
        StateEdge* chosen;
        for (;;)
        {
            s32 candidateCount = 0;
            for (j = 0; j < graph->edgeCount; j++)
            {
                StateEdge* candidate = &graph->edges[j];
                if (distance[candidate->b] == level && candidate->a == current)
                {
                    candidates[candidateCount++] = candidate;
                }
                else if ((candidate->flags & STATE_EDGE_FLAG_TWO_WAY) && distance[candidate->a] == level && candidate->b == current)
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
            if (chosen->anim != 0)
            {
                break;
            }
            if (chosen->a == current)
            {
                NotifyStateWalkerChange(self, self->currentEntry, chosen->b);
                self->currentEntry = current = chosen->b;
            }
            else
            {
                NotifyStateWalkerChange(self, self->currentEntry, chosen->a);
                self->currentEntry = current = chosen->a;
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
            if (chosen->a == current)
            {
                self->nextEntry = chosen->b;
                startTime = 0.0f;
                rate = self->speed;
            }
            else
            {
                self->nextEntry = chosen->a;
                rate = -self->speed;
                startTime = chosen->anim->length;
            }
            void* oldPlayer = self->player;
            self->edge = chosen;
            self->player = 0;
            if (chosen->anim != 0)
            {
                CreateAnimationPlayerWithoutPresetTargets(chosen->anim, (BaseObject*)self->object, startTime, rate, self->playerFlags, &self->player);
                if (self->player != 0)
                {
                    AddAnimationPlayerCallback(self->player, (void*)HandleStateWalkerTrackEnd, self);
                }
            }
            if (oldPlayer != 0)
            {
                ApplyListedPoseSources((AnimationPlayer*)oldPlayer, 0);
                StopAnimationPlayer((AnimationPlayer*)oldPlayer);
            }
            goto done;
        }
    }
fail:
    self->edge = 0;
    if (self->player != 0)
    {
        ApplyListedPoseSources(self->player, 0);
        StopAnimationPlayer(self->player);
        self->player = 0;
    }
done:
    PopBackMemoryMark();
    CallStateWalkerListeners(self, STATE_WALKER_MESSAGE_EDGE_STARTED, self);
}

// Notifies the change from the current to the next state and makes the next state the current
// one.
void CommitStateWalkerArrival(StateWalker* self)
{
    NotifyStateWalkerChange(self, self->currentEntry, self->nextEntry);
    s32 arrived = self->nextEntry;
    self->nextEntry = -1;
    self->currentEntry = arrived;
}

// Callback on the walker's animation player: when its own player reaches the end of the edge's
// animation, commits the arrival and starts the next edge.
void HandleStateWalkerTrackEnd(StateWalker* self, s32 code, AnimationPlayer* player)
{
    if (code == ANIMATION_PLAYER_NOTIFY_END && player == self->player) {
        CommitStateWalkerArrival(self);
        StartNextStateWalkerEdge(self);
    }
}

// Moves the walker's animation forward by dt seconds: finished edges are committed and the next
// edge started, until the time is used up inside one edge.
void AdvanceStateWalkerTime(StateWalker* self, f32 dt)
{
    f32 remaining = dt;
    AnimationPlayer* player;
    while ((player = self->player) != 0) {
        f32 edgeTimeLeft = player->anim->length - player->time;
        if (remaining < edgeTimeLeft) {
            SeekAnimationPlayer(player, 1, remaining, 1.0f);
            break;
        }
        remaining = remaining - edgeTimeLeft;
        CommitStateWalkerArrival(self);
        StartNextStateWalkerEdge(self);
    }
}

// Sends a message (kind, payload) to the walker's object and to each queued call on the walker's list.
void CallStateWalkerListeners(StateWalker* self, s32 kind, void* payload)
{
    BaseObject* object = (BaseObject*)self->object;
    if (object != 0) {
        object->desc->sendNotification(object, kind, payload);
    }
    // Each call's next link is read before the call, which may take the call off the list.
    QueuedCall* link = self->calls;
    while (link != 0) {
        void* listener = link->arg;
        void (*notify)(void* arg, s32 kind, void* payload) = link->notify;
        link = link->next;
        notify(listener, kind, payload);
    }
}

// Adds a listener for the walker's messages to its call list (AddCallbackNode on the world).
void AddStateWalkerListener(StateWalker* self, PlacedObject** listener)
{
    AddCallbackNode(self->owner->world, (ObjectCallback**)&self->calls, (void*)(*listener)->pendingStartLink.prev, listener);
}

// Triggers script event 0xE on the graph with the walker and the keys of the two states (-1 for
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
    TriggerScriptEvent(self->owner, STATE_GRAPH_EVENT_STATE_CHANGE, 3, args);
}

// Initialises the agent: close radius 2000, reach radius and heights 300, no close zone, no
// beam, and its 17 look entries set to id -1.
void InitFlashlightGuard(FlashlightGuard* self)
{
    InitAgent(self);
    self->closeRadius = 2000.0f;
    self->reachRadius = 300.0f;
    self->reachHeight = 300.0f;
    self->closeHeight = 300.0f;
    self->closeZoneId = -1;
    self->closeZone = 0;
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
            entry->obj = 0;
        } else {
            entry->obj = (void*)FindFirstObjectByIdMode4(self->world, entry->id, self);
        }
    }

    // The beam: the class 0x60 object with the beam id; the others are taken out.
    PushBackMemoryMark();
    BaseObject* beam = 0;
    s32 count = GatherObjectsById(self->world, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_GROUP, FLASHLIGHT_BEAM_CLASS, self, 0, 0);
    BaseObject** list = (BaseObject**)AllocateBackMemory(count * sizeof(BaseObject*));
    count = GatherObjectsById(self->world, OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_GROUP, FLASHLIGHT_BEAM_CLASS, self, count, list);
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
    self->beam = beam;
    PopBackMemoryMark();
    // An aim pose source turns the beam. Each field goes through self->beamAim: an AimAttachment
    // local, from the call or from the field, changes the code.
    if (self->beam != 0) {
        self->beamAim = CreatePoseSource(self->world, (PlacedObject*)self->beam, (const AttachmentMethods*)g_aimSwitchPoseSourceMethods);
        ((AimAttachment*)self->beamAim)->rotationMode = 2;
        ((AimAttachment*)self->beamAim)->hasTarget = 1;
        ((AimAttachment*)self->beamAim)->f84 = ((AimAttachment*)self->beamAim)->f80 = 0;
        InsertAttachment((PlacedObject*)self->beam, (Attachment*)self->beamAim);
        self->bindingObject = (s32)self->beam;
    }
}

// Sets the id of the look entry for one agent state (script setter); the index check's result
// is not used, the id is written either way.
void SetFlashlightGuardLookId(FlashlightGuard* self, s32 state, s32 id)
{
    (void)IsAgentSlotIndex(state);
    self->lookEntries[state].id = id;
}

// Adds an object id to the agent's list of excluded objects (at most 4).
void AddFlashlightGuardExcludedId(FlashlightGuard* self, s32 id)
{
    s32 count = self->excludedCount;
    if (count >= 0 && count < 4) {
        self->excludedObjects[count].id = id;
        count++;
        self->excludedCount = count;
    }
}

// Starts the agent, resolves its objects, its close zone (by id, nearest group level) and each
// of its excluded objects (nearest group level, unattached ones too).
void StartFlashlightGuard(FlashlightGuard* self)
{
    StartAgent(self);
    ResolveFlashlightGuardObjects(self);
    if (self->closeZoneId != -1) {
        self->closeZone = (ObjectGatherer*)FindFirstObjectByIdMode4(self->world, self->closeZoneId, self);
    }
    for (s32 i = 0; i < self->excludedCount; i++) {
        IdObjectSlot* excluded = &self->excludedObjects[i];
        excluded->obj = (void*)FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, excluded->id, self);
    }
}

// Gather filter for the guard's sight lines: whether the collider counts as something that
// blocks them: not a part left out of queries, not a root of kind 5 or 0x4C, and not a
// descendant of one of the agent's excluded objects.
s32 IsFlashlightSightBlocker(FlashlightGuard* self, Collider* ent)
{
    if (ent->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) {
        return 0;
    }
    if (IsObjectOfKind(ent->root, 5) != 0) {
        return 0;
    }
    if (IsObjectOfKind(ent->root, 0x4C) != 0) {
        return 0;
    }
    for (s32 i = 0; i < self->excludedCount; i++) {
        if (IsObjectDescendantOf(ent, (BaseObject*)self->excludedObjects[i].obj) != 0) {
            return 0;
        }
    }
    return 1;
}

// Whether the guard sees its target (slot 0x16C of class 0x09): not while select is held or the
// guard is blinded; the target must be near enough (or inside the beam), the player not hidden,
// and a sight line from the guard to one of the four points around the target for the squad
// state must be unblocked. The target test is one block that falls to
// the shared `return 0`, which keeps the last test a branch (jump.c makes a store-flag of
// `if (c) return 1; return 0;` only when nothing else reaches that return). The point count is
// set in each arm of the switch and never on the default path, so it stays a variable equal to
// 4 that global-alloc leaves without a register (retail's `li v0,4` at each use), and it bounds
// both loops, which share one index (docs/toolchain/loops.md, "A count set in each arm").
s32 CanFlashlightGuardSeeTarget(FlashlightGuard* self)
{
    if (IsPadSelectFlagHeld(self->world) != 0 || self->blinded != 0) return 0;
    if (self->alwaysSees != 0) return 1;
    PlacedObject* target = (PlacedObject*)self->desc08()->selectTarget(self);
    if (target != 0) {
        if (self->beam == 0 || self->state == AGENT_STATE_DEFEATED || self->state == AGENT_STATE_HURT) return 0;
        // The point looked at: a player's ground contact (or 70 below its centre), else the
        // target's position.
        Vec4 lookPoint;
        if (IsObjectOfKind(target, 6) != 0) {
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
        if (self->closeZone != 0) {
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
            if (self->soundLevel == 0) self->soundLevel = PushSoundLevel(FLASHLIGHT_GUARD_NEAR_SOUND_LEVEL);
        } else {
            RemoveSoundLevelAndRecompute((SoundLevelEntry*)self->soundLevel);
            self->soundLevel = 0;
        }
        // Outside the beam, the target must be within the guard's reach.
        if (IsPointInsideObjectFaces((ScalingVolume*)self->beam, &lookPoint) == 0) {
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
        Vec4* eye = self->sightOrigin != 0 ? &self->sightOrigin->worldPos : &self->worldPos;
        PushBackMemoryMark();
        Vec4 boxMin = *eye;
        Vec4 boxMax = *eye;
        Vec4* points = (Vec4*)AllocateBackMemory(pointCount * sizeof(Vec4));
        s32 blockerCount;
        Collider** blockers;
        s32 i;
        // The points in the world, and the box around them and the eye to gather blockers in.
        for (i = 0; i < pointCount; i++) {
            TransformPointBetweenFrames(target, 0, (Vec4*)(pointTable + i * 4), &points[i]);
            Vu0::Q(boxMin) = Vu0::Min(Vu0::Q(boxMin), Vu0::Q(points[i]));
            Vu0::Q(boxMax) = Vu0::Max(Vu0::Q(boxMax), Vu0::Q(points[i]));
        }
        GatherCollidersInBox(self->world, 0, &boxMin, &boxMax, (s32 (*)(void*, Collider*))IsFlashlightSightBlocker, self, &blockerCount, &blockers);
        for (i = 0; i < pointCount; i++) {
            if (FindNearestSpanObject(0, eye, &points[i], blockerCount, blockers, 0) == 0) break;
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
    AimAttachment *aim;
    s32 squadState;
    s32 target;
    f32 beamScale;

    if (self->beam == 0) {
        return;
    }
    aim = (AimAttachment *)self->beamAim;
    squadState = GetGuardSquadState(self);
    switch (squadState) {
    // Calm or searching: the look target or straight ahead; the beam widens while searching.
    case AGENT_SQUAD_STATE_CALM:
    case AGENT_SQUAD_STATE_SEARCHING:
        if ((void *)self->lookTarget != 0) {
            aim->target = (void *)self->lookTarget;
            aim->point = *(Vec4 *)&g_zeroVector;
        } else {
            aim->target = self;
            aim->point = *(Vec4 *)g_defaultLookPoint;
        }
        beamScale = 1.3f;
        if (squadState == AGENT_SQUAD_STATE_CALM) {
            beamScale = 1.0f;
        }
        break;
    // Alerted: the look target, else ahead when facing is blocked, else the guard's target.
    case AGENT_SQUAD_STATE_ALERTED:
        if ((void *)self->lookTarget != 0) {
            aim->target = (void *)self->lookTarget;
            aim->point = *(Vec4 *)&g_zeroVector;
        } else if (IsAgentFacingBlocked(self) != 0) {
            aim->target = self;
            aim->point = *(Vec4 *)g_defaultLookPoint;
        } else {
            target = (s32)self->desc08()->selectTarget(self);
            if (target != 0) {
                aim->target = (void *)target;
                aim->point = *(Vec4 *)&g_zeroVector;
            } else {
                aim->target = self;
                aim->point = *(Vec4 *)g_defaultLookPoint;
            }
        }
        beamScale = 1.3f;
        break;
    // No squad: ahead, with the beam shrunk.
    case AGENT_SQUAD_STATE_EMPTY:
        aim->target = self;
        aim->point = *(Vec4 *)g_defaultLookPoint;
        beamScale = 0.1f;
        break;
    }
    ((ScalingVolume*)self->beam)->targetScale = beamScale;
}

// After the base state entry: the search state resets the clip-end count, the defeated state
// takes the beam out and releases the sound level; the look target is then the object of the
// look entry for the new state.
void EnterFlashlightGuardState(FlashlightGuard* self, s32 evt, Animation* arg)
{
    EnterAgentState(self, evt, arg);
    switch (self->state) {
    case AGENT_STATE_SEARCH:
        self->searchClipCount = 0;
        break;
    case AGENT_STATE_DEFEATED: {
        BaseObject* beam = ((BaseObject*)self->beam);
        if (beam != 0) {
            beam->desc->removeFromParent(beam);
        }
        ReleaseSoundLevel((SoundLevelEntry*)self->soundLevel);
        self->soundLevel = 0;
        break;
    }
    }
    self->lookTarget = (s32)self->lookEntries[self->state].obj;
}

// Whether the target is in range by the base test and by the class's own method (slot 87).
s32 CanFlashlightGuardAttackTarget(FlashlightGuard* self)
{
    if (CanAgentAttackTarget(self) == 0) {
        return 0;
    }
    return self->desc08()->canSeeTarget(self);
}

// The agent's answer to a search poll: 1 when defeated; while searching, once a clip has ended,
// 2 after more than 5 s in the state and 1 sooner; otherwise 0.
s32 AnswerFlashlightGuardSearchPoll(FlashlightGuard* self)
{
    if (self->state == AGENT_STATE_DEFEATED) {
        return 1;
    }
    if (self->state == AGENT_STATE_SEARCH && self->searchClipCount > 0) {
        if (5.0f < g_gameTime - self->stateTime) {
            return 2;
        }
        return 1;
    }
    return 0;
}

// After the base handling, a clip end from the agent's state player counts one more search
// clip.
void HandleFlashlightGuardNotification(FlashlightGuard* self, s32 code, void* req)
{
    HandleAgentNotification(self, code, (AgentNotification*)req);
    if (code == ANIMATION_PLAYER_NOTIFY_CLIP_END) {
        if (req == self->statePlayer) {
            self->searchClipCount++;
        }
    }
}

// Freezes or unfreezes the collider; freezing also releases the agent's sound level.
void SetFlashlightGuardFrozen(FlashlightGuard* self, s32 frozen)
{
    SetColliderFrozen(self, frozen);
    if (frozen != 0) {
        ReleaseSoundLevel((SoundLevelEntry*)self->soundLevel);
        self->soundLevel = 0;
    }
}
