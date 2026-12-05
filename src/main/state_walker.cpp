// SPDX-License-Identifier: CC0-1.0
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

// v limited to lo..hi.
static inline f32 ClampBetween(f32 v, f32 lo, f32 hi)
{
    if (v < lo) {
        return lo;
    }
    if (hi < v) {
        return hi;
    }
    return v;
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
    Vec4 b;
    Vec4 a;
    Vec4 tri[3];
    Point2 uv[3];
    Vec4 edge[3];
    f32 u;
    f32 v;
    // The segment's ends, in the object's frame.
    BaseObject* end = obj->linkRecord->second;
    TransformPointBetweenFrames((PlacedObject*)end->parent, obj, (Vec4*)&((TransformObject*)end)->pos, &b);
    end = obj->linkRecord->followed;
    TransformPointBetweenFrames((PlacedObject*)end->parent, obj, (Vec4*)&((TransformObject*)end)->pos, &a);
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
        StripPoint* pt = &self->points[i];
        if (pt->flags & 0x8000) {
            continue;
        }
        // The triangle's plane; skip it when both ends lie on the same side.
        Vec4 n;
        Vec4 p;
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
        Vu0::Q(n) = Vu0::DivX(c, Vu0::Length(c)).q;
        f32 d0 = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Vec::Of(n), Vu0::Vec::Of(tri[0])));
        f32 da = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Vec::Of(n), Vu0::Vec::Of(a))) - d0;
        f32 db = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Vec::Of(n), Vu0::Vec::Of(b))) - d0;
        if (da >= 0.0f && db >= 0.0f) {
            continue;
        }
        if (da < 0.0f && db < 0.0f) {
            continue;
        }
        // Where the segment crosses the plane, and that point's strip coordinates from its
        // distances to the edges; it is inside when it is behind all three.
        f32 t = da / (da - db);
        Vu0::Q(p) = Vu0::Add(Vu0::MulX(Vu0::Vec::Of(a), Vu0::Vec::Scalar(1.0f - t)), Vu0::MulX(Vu0::Vec::Of(b), Vu0::Vec::Scalar(t))).q;
        f32 su = 0.0f;
        f32 sv = 0.0f;
        for (j = 0; j < 3; j++) {
            Vec4 m;
            Vu0::Vec e = Vu0::Cross(Vu0::Vec::Of(edge[j]), Vu0::Vec::Of(n));
            Vu0::Q(m) = Vu0::DivX(e, Vu0::Length(e)).q;
            f32 dv = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Vec::Of(m), Vu0::Vec::Of(tri[order[j]])));
            f32 dp = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Vec::Of(m), Vu0::Vec::Of(p))) - dv;
            if (0.0f < dp) {
                break;
            }
            f32 w = dp / (Vu0::ToFloatMoved(Vu0::Dot(Vu0::Vec::Of(m), Vu0::Vec::Of(tri[next[j]]))) - dv);
            su += w * uv[next[j]].x;
            sv += w * uv[next[j]].y;
        }
        if (j >= 3) {
            u = su;
            v = sv;
            break;
        }
    }
    // Ease the cursor toward the coordinates, flipped, offset and clamped.
    Vec3 ramp = { 1.0f, 0.1f, 0.1f };
    f32 iu = 1.0f - u;
    f32 iv = 1.0f - v;
    f32 cu = ClampBetween(iu - self->uOffset, self->uMin, self->uMax);
    f32 cv = ClampBetween(iv - self->vOffset, self->vMin, self->vMax);
    ApproachValueWithRamp(self->cursor.u, cu, g_gameClock.dt, (RampProfile*)&ramp, 0);
    ApproachValueWithRamp(self->cursor.v, cv, g_gameClock.dt, (RampProfile*)&ramp, 0);
    SetCursorCoords(&self->cursor, cu, cv);
}

extern const char D_0024D278[8] = ".Kanji.";

LINKER_REMNANT(func_001B5B48);

// Maps an ASCII character (0x20 to 0x7E) to its 16-bit code in the font's character table:
// digits, upper case and lower case letters by a range base, punctuation by a table lookup; any
// other character gives 0.
u16 MapCharToCode(u8 ch)
{
    s32 base = 0;
    s32 idx;
    // The character's table base (punctuation) or range (digits, upper and lower case).
    if (ch >= 0x20 && ch < 0x30) {
        base = 1;
    } else if (ch >= 0x30 && ch < 0x3A) {
        idx = 0;
    } else if (ch >= 0x3A && ch < 0x41) {
        base = 0xB;
    } else if (ch >= 0x41 && ch < 0x5B) {
        idx = 1;
    } else if (ch >= 0x5B && ch < 0x61) {
        base = 0x25;
    } else if (ch >= 0x61 && ch < 0x7B) {
        idx = 2;
    } else if (ch >= 0x7B && ch < 0x7F) {
        base = 0x3F;
    } else {
        return 0;
    }
    // Punctuation from the table, digits and letters from their range's first code.
    u16 code;
    if (base != 0) {
        SjisCharEntry* e = &g_sjisCharTable[ch - (base + 0x1F)];
        code = e->code;
    } else {
        code = g_sjisCharRanges[idx].code + ch - g_sjisCharRanges[idx].id;
    }
    return code;
}

// Converts a string to 16-bit character codes (MapCharToCode) with the two bytes of each code
// swapped, and a 0 at the end.
void ConvertStringToCharCodes(u8* src, u16* dst)
{
    s32 n = GetStringLength((const char*)src);
    s32 i;
    for (i = 0; i < n; i++) {
        u32 r = MapCharToCode(src[i]);
        u32 lo = (r & 0xFF) << 8;
        u32 hi = (r >> 8) & 0xFF;
        dst[i] = (u16)(hi | lo);
    }
    dst[i] = 0;
}

// Starts the placed object and sets flag bit 40 while clearing bits 32 and 33.
void StartCameraPositionedObject(CameraPositionedObject* self)
{
    StartPlacedObject(self);
    self->flags = (self->flags & 0xFFFFFCFFFFFFFFFFULL) | 0x10000000000ULL;
}

// Updates the object, then moves it to the camera's position, keeping its own height unless it
// follows the camera's.
void MoveObjectToCamera(CameraPositionedObject* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
    Vec4* src = (Vec4*)g_camera->position;
    Vec4 q = *src;
    if (self->followHeight == 0) {
        q.z = self->worldPos.z;
    }
    self->desc02()->setPosition(self, &q);
}

// Links count slots of v bytes from the pool's base into a singly linked free list (each slot's
// first word points to the next, the last to 0).
void BuildFreeList(FreeListPool* s, s32 v, s32 n)
{
    u32 cur = (u32)s->base;
    s->size = v;
    s->head = (void*)cur;
    for (s32 i = 1; i < n; i++) {
        u32 prev = cur;
        s32 a = s->size;
        cur = (u32)s->base + i * a;
        *(u32*)prev = cur;
    }
    *(u32*)cur = 0;
}

// Allocates count slots of size rounded up to 8 and builds the free list.
void InitSlotPool(FreeListPool* s, s32 size, s32 count)
{
    s32 stride = (size + 7) & ~7;
    s->base = AllocateFrontMemory(stride * count);
    BuildFreeList(s, stride, count);
}

// Allocates size*count bytes (plus 0x30) and builds a free list of count slots, with the first
// slot aligned to 0x40.
void InitAlignedSlotPool(FreeListPool* s, s32 size, s32 count)
{
    s32 addr = (s32)AllocateFrontMemory(size * count + 0x30);
    s->base = (void*)((addr + 0x3F) & -0x40);
    BuildFreeList(s, size, count);
}

LINKER_REMNANT(func_001B5E98);

// Takes the first slot off the pool's free list, or gives back 0 when it is empty.
void* PopFreeSlot(FreeListPool* pool)
{
    FreeSlot* n = (FreeSlot*)pool->head;
    if (n != 0) {
        pool->head = n->next;
    }
    return n;
}

// PopFreeSlot on the pool.
void* TakePoolSlot(FreeListPool* pool)
{
    return PopFreeSlot(pool);
}

// Takes a slot from the pool's free list, zeroed.
void* PopZeroedFreeSlot(FreeListPool* pool)
{
    void* p = PopFreeSlot(pool);
    FillMemory(p, 0, pool->size);
    return p;
}

// Puts a slot back at the head of the pool's free list (nothing for 0).
void PushFreeSlot(FreeListPool* list, void* item)
{
    if (item) {
        ((FreeSlot*)item)->next = (FreeSlot*)list->head;
        list->head = item;
    }
}

LINKER_REMNANT(func_001B5F48);

// Reads a state graph from a stream: its states (a key and an extra link each, links resolved to
// indexes), its edges (animation flag, the two states, flags and a weight), its property records,
// and the animation object of each edge that has one (created, loaded and started).
void LoadStateGraph(StateGraph* self, BufferedStream* s)
{
    s32 i;
    s32 j;
    SetListLinkOffset(&self->walkers, 8);
    // The states, then their extra links turned from keys into indexes.
    self->stateCount = ReadBufferedU8(s);
    self->states = (StateEntry*)AllocateFrontMemory(self->stateCount * sizeof(StateEntry));
    for (i = 0; i < self->stateCount; i++) {
        StateEntry* e = &self->states[i];
        e->key = ReadBufferedS16(s);
        e->extra = ReadBufferedS16(s);
    }
    for (i = 0; i < self->stateCount; i++) {
        StateEntry* e = &self->states[i];
        if (e->extra != -1) {
            e->extra = FindStateEntryIndexOrZero(self, e->extra);
        }
    }
    // The edges.
    self->edgeCount = ReadBufferedU8(s);
    self->edges = (StateEdge*)AllocateFrontMemory(self->edgeCount * sizeof(StateEdge));
    for (j = 0; j < self->edgeCount; j++) {
        StateEdge* e = &self->edges[j];
        e->anim = (Animation*)ReadBufferedS8(s);
        e->a = FindStateEntryIndexOrZero(self, ReadBufferedS16(s));
        e->b = FindStateEntryIndexOrZero(self, ReadBufferedS16(s));
        e->flags = ReadBufferedS32(s);
        e->weight = ReadBufferedFloat(s);
    }
    ReadPropertyRecords(self, s);
    ReadBufferedS16(s);
    // The animation object of each edge that has one.
    for (j = 0; j < self->edgeCount; j++) {
        StateEdge* e = &self->edges[j];
        if (e->anim != 0) {
            s32 kind = ReadBufferedS16(s);
            s32 b = ReadBufferedS16(s);
            s32 c = ReadBufferedS16(s);
            BaseObject* o = CreateTypedRecord(kind, self->world, self->parent, b, c);
            e->anim = (Animation*)o;
            o->desc->load(o, s);
            ResolveAndStartObject(o);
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
    s32 i = 0;
    s32 n = self->edgeCount;
    Animation* e = 0;
    if (n > 0) {
        StateEdge* p = self->edges;
        do {
            e = p->anim;
            i++;
            p++;
        } while (i < n && e == 0);
    }
    BaseObject* r;
    if (self->edgeCount > 0 && e != 0 && e->id != -1) {
        r = FindFirstObjectByIdMode4(self->world, e->id, self);
    } else {
        r = 0;
    }
    CreateStateWalker(self, (void*)r, -1, 0);
}

// Creates a walker on a state graph for an object, takes it from the world's pool and lists it,
// optionally places it at the state with key startKey (notifying the change), picks its first edge
// (StartNextStateWalkerEdge) and sends script event 0x11.
StateWalker* CreateStateWalker(StateGraph* self, void* object, s32 startKey, s32 playerFlags)
{
    StateWalker* obj = (StateWalker*)PopZeroedFreeSlot(&self->world->walkerHandlePool);
    obj->object = object;
    obj->vt = (void*)&g_stateWalkerMethods;
    obj->playerFlags = playerFlags;
    obj->speed = 1.0f;
    obj->owner = self;
    obj->nextEntry = -1;
    AppendToList(&self->world->walkerHandles, obj);

    AppendToList(&self->walkers, obj);
    if (startKey != -1) {
        s32 v = FindStateEntryIndexOrZero(self, startKey);
        obj->currentEntry = v;
        obj->index = v;
        NotifyStateWalkerChange(obj, -1, v);
    }
    StartNextStateWalkerEdge(obj);
    StateWalker** pp = &obj;
    TriggerScriptEvent(self, 0x11, 1, (void*)&pp);
    return obj;
}

// The walker in the graph's list whose object is key, or 0.
void* FindListNodeByKey(StateGraph* self, void* key)
{
    ListFrame frame;
    StateWalker* node = (StateWalker*)self->walkers.head;
    if (node != 0) {
        do {
            if (node->object == key) {
                return node;
            }
            node = node->next;
        } while (node != 0);
    }
    return 0;
}

// The index of the state with that key in the graph, or -1.
s32 FindStateEntryIndex(StateGraph* self, s32 key)
{
    s32 count = self->stateCount;
    if (count > 0) {
        StateEntry* p = self->states;
        s32 i = 0;
        do {
            if (p->key == key) {
                return i;
            }
            i++;
            p++;
        } while (i < count);
    }
    return -1;
}

// FindStateEntryIndex, but 0 instead of -1 when the key is not there.
s32 FindStateEntryIndexOrZero(void* self, s32 key)
{
    s32 r = FindStateEntryIndex((StateGraph*)self, key);
    return r < 0 ? 0 : r;
}

// The key of state number n of the graph (states are 8 bytes each).
u32 GetStateEntryKey(StateGraph* self, s32 index)
{
    index = (index << 3) + (u32)self->states;
    return *(u32*)index;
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
    TriggerScriptEvent(owner, 0x12, 0, 0);
}

// Sets the state the walker is heading for (by key, -1 for none); when that is a change it
// commits the current edge if it is flagged 2, stopping its player, and starts the next edge if
// no player runs.
void SetStateWalkerTarget(StateWalker* self, s32 key)
{
    s32 v;
    if (key != -1) {
        v = FindStateEntryIndexOrZero(self->owner, key);
    } else {
        v = -1;
    }
    if (v != self->index) {
        self->index = v;
        StateEdge* p = self->edge;
        if (p != 0 && (p->flags & 2)) {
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
    s32 idx = self->index;
    s32 v;
    if (idx >= 0) {
        v = ((StateGraph*)self->owner)->states[idx].key;
    } else {
        v = -1;
    }
    *out = v;
}

// Gives through *out the key of the state the walker is in, or -1.
void GetStateWalkerCurrentKey(StateWalker* self, s32* out)
{
    s32 idx = self->currentEntry;
    s32 v;
    if (idx >= 0) {
        v = ((StateGraph*)self->owner)->states[idx].key;
    } else {
        v = -1;
    }
    *out = v;
}

// Gives through *out the key of the state the walker is moving to along its current edge, or
// -1.
void GetStateWalkerNextKey(StateWalker* self, s32* out)
{
    s32 value;
    if (self->nextEntry >= 0) {
        value = ((StateGraph*)self->owner)->states[self->nextEntry].key;
    } else {
        value = -1;
    }
    *out = value;
}

// Sets the walker's speed and passes it on to its animation player if one is playing.
void SetStateWalkerSpeed(StateWalker* self, f32 v)
{
    self->speed = v;
    if (self->player != 0) {
        SetAnimationPlayerSpeed(self->player, v);
    }
}

// Moves the walker at once to the state with that key (notifying the change), then starts its
// next edge; nothing happens when it is already there.
void TeleportStateWalker(StateWalker* self, s32 key)
{
    s32 entry = FindStateEntryIndexOrZero(self->owner, key);
    if (self->currentEntry == entry) {
        s32 v = self->index;
        if (v == entry || v == -1) {
            return;
        }
    }
    NotifyStateWalkerChange(self, self->currentEntry, entry);
    self->index = entry;
    self->currentEntry = entry;
    self->nextEntry = -1;
    StartNextStateWalkerEdge(self);
}

// Moves a state walker toward its target state: a breadth-first search over the edges (flag 1
// makes one two-way) gives the step count, then the path is walked choosing at random by weight
// among the edges on shortest paths. Edges without an animation are taken at once, the first one
// with an animation is started as the walker's animation. Index -1 when there is no path.
void StartNextStateWalkerEdge(StateWalker* self)
{
    StateGraph* g = self->owner;
    PushBackMemoryMark();
    // At the target already: take the state's extra link as the next target.
    if (self->index == self->currentEntry)
    {
        self->index = g->states[self->index].extra;
    }
    s32 target = self->index;
    if (target == -1)
    {
        goto fail;
    }
    {
        // Breadth-first: each state's distance in steps from the current one, until the target is
        // reached; a loop edge at the current state counts as one step.
        s32 cur = self->currentEntry;
        s32* dist = (s32*)AllocateBackMemory(g->stateCount * 4);
        s32 i;
        s32 j;
        StateEdge* p;
        for (i = 0; i < g->stateCount; i++)
        {
            dist[i] = (i == cur) ? 0 : -1;
        }
        s32 level = 1;
        for (;;)
        {
            s32 changed = 0;
            for (j = 0; j < g->edgeCount; j++)
            {
                p = &g->edges[j];
                if (dist[p->a] == level - 1 && dist[p->b] < 0)
                {
                    dist[p->b] = level;
                    changed = 1;
                }
                if ((p->flags & 1) && dist[p->b] == level - 1 && dist[p->a] < 0)
                {
                    dist[p->a] = level;
                    changed = 1;
                }
            }
            if (level == 1)
            {
                for (j = 0; j < g->edgeCount; j++)
                {
                    p = &g->edges[j];
                    if (p->a == cur && p->b == cur)
                    {
                        dist[cur] = 1;
                        changed = 1;
                    }
                }
            }
            if (!changed)
            {
                break;
            }
            if (dist[target] > 0)
            {
                goto found;
            }
            level++;
        }
        if (dist[target] < 0)
        {
            self->index = -1;
            goto fail;
        }
        // Keep only the target at the final distance, then number back from the target the
        // states that lie on a shortest path to it.
    found:
        for (i = 0; i < g->stateCount; i++)
        {
            if (i != target && dist[i] == level)
            {
                dist[i] = -1;
            }
        }
        for (s32 m = level; m > 1; m--)
        {
            level++;
            for (j = 0; j < g->edgeCount; j++)
            {
                p = &g->edges[j];
                if (dist[p->b] == level - 1 && dist[p->a] == m - 1)
                {
                    dist[p->a] = level;
                }
                if ((p->flags & 1) && dist[p->a] == level - 1 && dist[p->b] == m - 1)
                {
                    dist[p->b] = level;
                }
            }
        }
        // Step along shortest paths, picking among the candidate edges at random by weight; edges
        // without an animation are taken at once.
        StateEdge** cand = (StateEdge**)AllocateBackMemory(g->edgeCount * 4);
        StateEdge* e;
        for (;;)
        {
            s32 n = 0;
            for (j = 0; j < g->edgeCount; j++)
            {
                StateEdge* c = &g->edges[j];
                if (dist[c->b] == level && c->a == cur)
                {
                    cand[n++] = c;
                }
                else if ((c->flags & 1) && dist[c->a] == level && c->b == cur)
                {
                    cand[n++] = c;
                }
            }
            f32 sum = 0.0f;
            for (i = 0; i < n; i++)
            {
                sum += cand[i]->weight;
            }
            f32 r = RandomFloatInRange(0.0f, sum);
            for (i = 0; i < n; i++)
            {
                r -= cand[i]->weight;
                if (r < 0.0f)
                {
                    break;
                }
            }
            e = cand[i];
            if (e->anim != 0)
            {
                break;
            }
            if (e->a == cur)
            {
                NotifyStateWalkerChange(self, self->currentEntry, e->b);
                self->currentEntry = cur = e->b;
            }
            else
            {
                NotifyStateWalkerChange(self, self->currentEntry, e->a);
                self->currentEntry = cur = e->a;
            }
            if (cur == target)
            {
                goto arrived;
            }
            level--;
        }
        // Play the chosen edge's animation, forwards or backwards by the direction it is taken in.
        {
            f32 fa;
            f32 fb;
            if (e->a == cur)
            {
                self->nextEntry = e->b;
                fa = 0.0f;
                fb = self->speed;
            }
            else
            {
                self->nextEntry = e->a;
                fb = -self->speed;
                fa = e->anim->length;
            }
            void* old = self->player;
            self->edge = e;
            self->player = 0;
            if (e->anim != 0)
            {
                CreateAnimationPlayerWithoutPresetTargets(e->anim, (BaseObject*)self->object, fa, fb, self->playerFlags, &self->player);
                if (self->player != 0)
                {
                    AddAnimationPlayerCallback(self->player, (void*)HandleStateWalkerTrackEnd, self);
                }
            }
            if (old != 0)
            {
                ApplyListedPoseSources((AnimationPlayer*)old, 0);
                StopAnimationPlayer((AnimationPlayer*)old);
            }
            goto done;
        }
    }
arrived:
    StartNextStateWalkerEdge(self);
    PopBackMemoryMark();
    return;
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
    CallStateWalkerListeners(self, 0x14, self);
}

// Notifies the change from the current to the next state and makes the next state the current
// one.
void CommitStateWalkerArrival(StateWalker* self)
{
    NotifyStateWalkerChange(self, self->currentEntry, self->nextEntry);
    s32 v = self->nextEntry;
    self->nextEntry = -1;
    self->currentEntry = v;
}

// When notification 5 comes from the walker's own player, commits its arrival and starts its
// next edge.
void HandleStateWalkerTrackEnd(StateWalker* self, s32 a, AnimationPlayer* b)
{
    if (a == 5 && b == self->player) {
        CommitStateWalkerArrival(self);
        StartNextStateWalkerEdge(self);
    }
}

// Moves the walker's animation forward by t seconds: finished edges are committed and the next
// edge started, until the time is used up inside one edge.
void AdvanceStateWalkerTime(StateWalker* self, f32 t)
{
    f32 rem = t;
    AnimationPlayer* item;
    while ((item = self->player) != 0) {
        f32 diff = item->anim->length - item->time;
        if (rem < diff) {
            SeekAnimationPlayer(item, 1, rem, 1.0f);
            break;
        }
        rem = rem - diff;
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
    QueuedCall* link = self->calls;
    if (link != 0) {
        do {
            void* obj = link->arg;
            void (*fn)(void* arg, s32 kind, void* payload) = link->notify;
            link = link->next;
            fn(obj, kind, payload);
        } while (link != 0);
    }
}

// Adds a listener for the walker's messages to its call list (AddCallbackNode on the world).
void AddStateWalkerListener(StateWalker* self, PlacedObject** p)
{
    AddCallbackNode(self->owner->world, (ObjectCallback**)&self->calls, (void*)(*p)->pendingStartLink.prev, p);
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
    TriggerScriptEvent(self->owner, 0xE, 3, args);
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
    s32 i = 16;
    IdObjectSlot* e = &self->lookEntries[16];
    do {
        e->id = -1;
        i--;
        e--;
    } while (i >= 0);
    self->beamId = -1;
}

// Finds the objects the flashlight guard uses: its sixteen look-at entries by id, and, among the
// objects of class 0x60, the one that matches its beam id (the others are started); then
// attaches an aim pose source to it.
void ResolveFlashlightGuardObjects(FlashlightGuard* self)
{
    s32 best = -1;
    // The look entries, by id.
    s32 j = 16;
    IdObjectSlot* e = self->lookEntries;
    do {
        s32 key = e->id;
        if (key == best) {
            e->obj = 0;
        } else {
            e->obj = (void*)FindFirstObjectByIdMode4(self->world, key, self);
        }
        e++;
        j--;
    } while (j >= 0);

    // The beam: the class 0x60 object with the beam id; the others are taken out.
    PushBackMemoryMark();
    best = 0;
    s32 count = GatherObjectsById(self->world, 0x201, 0x60, self, 0, 0);
    BaseObject** list = (BaseObject**)AllocateBackMemory(count << 2);
    count = GatherObjectsById(self->world, 0x201, 0x60, self, count, list);
    if (count > 0) {
        do {
            if (MatchesObjectId(*list, self->beamId) != 0) {
                best = (s32)*list;
            } else {
                (*list)->desc->removeFromParent(*list);
            }
            list++;
            count--;
        } while (count != 0);
    }
    self->beam = (void*)best;
    PopBackMemoryMark();
    // An aim pose source turns the beam.
    if (self->beam != 0) {
        self->beamAim = CreatePoseSource(self->world, (PlacedObject*)self->beam, (const AttachmentMethods*)g_aimSwitchPoseSourceMethods);
        ((AimAttachment*)self->beamAim)->rotationMode = 2;
        ((AimAttachment*)self->beamAim)->hasTarget = 1;
        ((AimAttachment*)self->beamAim)->f84 = ((AimAttachment*)self->beamAim)->f80 = 0;
        InsertAttachment((PlacedObject*)self->beam, (Attachment*)self->beamAim);
        self->bindingObject = (s32)self->beam;
    }
}

// Sets the id of one of the agent's look entries.
void SetFlashlightGuardLookId(FlashlightGuard* self, s32 index, s32 value)
{
    (void)IsAgentSlotIndex(index);
    self->lookEntries[index].id = value;
}

// Adds an object id to the agent's list of excluded objects (at most 4).
void AddFlashlightGuardExcludedId(FlashlightGuard* self, s32 value)
{
    s32 n = self->excludedCount;
    if ((u32)n < 4) {
        self->excludedObjects[n].id = value;
        n++;
        self->excludedCount = n;
    }
}

// Starts the agent, resolves its objects, its close zone (by id, lookup mode 4) and each of its
// excluded objects (lookup mode 0x104).
void StartFlashlightGuard(FlashlightGuard* self)
{
    StartAgent(self);
    ResolveFlashlightGuardObjects(self);
    if (self->closeZoneId != -1) {
        self->closeZone = (ObjectGatherer*)FindFirstObjectByIdMode4(self->world, self->closeZoneId, self);
    }
    if (self->excludedCount > 0) {
        s32 i = 0;
        IdObjectSlot* p = self->excludedObjects;
        do {
            p->obj = (void*)FindFirstObjectById(self->world, 0x104, p->id, self);
            p++;
            i++;
        } while (i < self->excludedCount);
    }
}

// Whether the collider counts as something that blocks the flashlight guard: not one with flag
// bit 43, not a root of kind 5 or 0x4C, and not a descendant of one of the agent's excluded
// objects.
s32 IsFlashlightSightBlocker(FlashlightGuard* self, Collider* ent)
{
    if (ent->colliderFlags & (1ULL << 43)) {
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

// Whether the beam can reach its target (slot 0x16C of class 0x09): not while select is
// held or the agent is busy; the target must be near enough (or inside the agent's volume), the
// player targetable, and no blocking collider may lie between the agent and each of the four
// corners of the target's box for its squad state. The target test is one block that falls to
// the shared `return 0`, which keeps the last test a branch (jump.c makes a store-flag of
// `if (c) return 1; return 0;` only when nothing else reaches that return). The corner count is
// set in each arm of the switch and never on the default path, so it stays a variable equal to
// 4 that global-alloc leaves without a register (retail's `li v0,4` at each use), and it bounds
// both loops, which share one index (docs/toolchain/loops.md, "A count set in each arm").
s32 CanFlashlightGuardSeeTarget(FlashlightGuard* self)
{
    if (IsPadSelectFlagHeld(self->world) != 0 || self->blinded != 0) return 0;
    if (self->alwaysSees != 0) return 1;
    PlacedObject* target = (PlacedObject*)self->desc08()->selectTarget(self);
    if (target != 0) {
        if (self->beam == 0 || self->state == 0xB || self->state == 0x10) return 0;
        // The point looked at: a player's ground contact (or 70 below its centre), else the
        // target's position.
        Vec4 a;
        if (IsObjectOfKind(target, 6) != 0) {
            if (((TurningCollider*)target)->groundContact != 0) {
                a = ((TurningCollider*)target)->groundContactPoint;
            } else {
                a = target->worldPos;
                a.z -= 70.0f;
            }
        } else {
            a = target->worldPos;
        }
        Vec4 delta;
        Vu0::Q(delta) = Vu0::Sub(Vu0::Q(a), Vu0::Q(self->worldPos));
        f32 dist = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(delta), Vu0::Q(delta))));
        s32 near;
        if (self->closeZone != 0) {
            near = TestPointAgainstObjectShape(self->closeZone, &a);
        } else {
            near = 0;
            if (dist < self->closeRadius) {
                if (__builtin_fabsf(delta.z) < self->closeHeight) near = 1;
            }
        }
        // While the target is near, the guard holds a sound level of -20 pushed; it is removed
        // once the target is no longer near.
        if (near != 0) {
            if (self->soundLevel == 0) self->soundLevel = PushSoundLevel(-0x14);
        } else {
            RemoveSoundLevelAndRecompute((SoundLevelEntry*)self->soundLevel);
            self->soundLevel = 0;
        }
        // Outside the beam, the target must be within the guard's reach.
        if (IsPointInsideObjectFaces((ScalingVolume*)self->beam, &a) == 0) {
            if (self->reachRadius < dist) return 0;
            if (self->reachHeight < __builtin_fabsf(delta.z)) return 0;
        }
        s32 v = GetGuardSquadState(self);
        if ((self->sightFlags & FLASHLIGHT_SIGHT_FLAG_IGNORES_HIDING) == 0) {
            if (v != 2) {
                if (IsPlayerHiddenFromAgent(self) != 0) return 0;
            }
        }
        if (self->sightFlags & FLASHLIGHT_SIGHT_FLAG_NO_LINE_OF_SIGHT) return 1;
        // Sight lines from the guard to four points around the target, for its alert state; any
        // unblocked one sees it.
        f32* table;
        s32 n;
        switch (v) {
        case 2:
            table = g_flashlightSightPointsAlerted;
            n = 4;
            break;
        case 0:
        case 1:
            table = g_flashlightSightPointsCalm;
            n = 4;
            break;
        }
        Vec4* pos = self->sightOrigin != 0 ? &self->sightOrigin->worldPos : &self->worldPos;
        PushBackMemoryMark();
        Vec4 lo = *pos;
        Vec4 hi = *pos;
        Vec4* buf = (Vec4*)AllocateBackMemory(n << 4);
        s32 count;
        Collider** list;
        s32 i;
        for (i = 0; i < n; i++) {
            TransformPointBetweenFrames(target, 0, (Vec4*)(table + i * 4), &buf[i]);
            Vu0::Q(lo) = Vu0::Min(Vu0::Q(lo), Vu0::Q(buf[i]));
            Vu0::Q(hi) = Vu0::Max(Vu0::Q(hi), Vu0::Q(buf[i]));
        }
        GatherCollidersInBox(self->world, 0, &lo, &hi, (s32 (*)(void*, Collider*))IsFlashlightSightBlocker, self, &count, &list);
        for (i = 0; i < n; i++) {
            if (FindNearestSpanObject(0, pos, &buf[i], count, list, 0) == 0) break;
        }
        PopBackMemoryMark();
        if (i < n) return 1;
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
    AimAttachment *t;
    s32 r;
    s32 res;
    f32 f;

    if (self->beam == 0) {
        return;
    }
    t = (AimAttachment *)self->beamAim;
    r = GetGuardSquadState(self);
    switch (r) {
    // Calm (0) or suspicious (1) [inference]: the look target or straight ahead.
    case 0:
    case 1:
        if ((void *)self->lookTarget != 0) {
            t->target = (void *)self->lookTarget;
            t->point = *(Vec4 *)&g_zeroVector;
        } else {
            t->target = self;
            t->point = *(Vec4 *)g_defaultLookPoint;
        }
        f = 1.3f;
        if (r == 0) {
            f = 1.0f;
        }
        break;
    // Alerted: the look target, else ahead when facing is blocked, else the guard's target.
    case 2:
        if ((void *)self->lookTarget != 0) {
            t->target = (void *)self->lookTarget;
            t->point = *(Vec4 *)&g_zeroVector;
        } else if (IsAgentFacingBlocked(self) != 0) {
            t->target = self;
            t->point = *(Vec4 *)g_defaultLookPoint;
        } else {
            res = (s32)self->desc08()->selectTarget(self);
            if (res != 0) {
                t->target = (void *)res;
                t->point = *(Vec4 *)&g_zeroVector;
            } else {
                t->target = self;
                t->point = *(Vec4 *)g_defaultLookPoint;
            }
        }
        f = 1.3f;
        break;
    // State 3: ahead, with the beam shrunk.
    case 3:
        t->target = self;
        t->point = *(Vec4 *)g_defaultLookPoint;
        f = 0.1f;
        break;
    }
    ((ScalingVolume*)self->beam)->targetScale = f;
}

// After the base state entry: state 6 resets the clip-end count, state 0xB tells the beam
// and releases the sound level; the look target is then set from a table indexed by the new
// state.
void EnterFlashlightGuardState(FlashlightGuard* self, s32 evt, Animation* arg)
{
    EnterAgentState(self, evt, arg);
    switch (self->state) {
    case 6:
        self->searchClipCount = 0;
        break;
    case 0xB: {
        BaseObject* p = ((BaseObject*)self->beam);
        if (p != 0) {
            p->desc->removeFromParent(p);
        }
        ReleaseSoundLevel((SoundLevelEntry*)self->soundLevel);
        self->soundLevel = 0;
        break;
    }
    }
    // address arithmetic over a variable index
    self->lookTarget = *(s32*)((u8*)self + (self->state << 3) + 0xC3C);
}

// Whether the target is in range by the base test and by the class's own method (slot 87).
s32 CanFlashlightGuardAttackTarget(FlashlightGuard* self)
{
    if (CanAgentAttackTarget(self) == 0) {
        return 0;
    }
    return self->desc08()->canSeeTarget(self);
}

// The agent's answer to a search poll: 1 in state 11, 2 in state 6 once a clip has ended and
// more than 5 s have passed in the state, 1 in state 6 sooner after a clip end, otherwise 0.
s32 AnswerFlashlightGuardSearchPoll(FlashlightGuard* self)
{
    s32 r;
    if (self->state == 11) {
        goto ret1;
    }
    if (self->state != 6) {
        goto ret0;
    }
    if (self->searchClipCount <= 0) {
        goto ret0;
    }
    if (5.0f < g_gameTime - self->stateTime) {
        r = 2;
        return r;
    }
ret1:
    return 1;
ret0:
    r = 0;
    return r;
}

// After the base handling, notification 7 from the agent's state player counts one more clip
// end.
void HandleFlashlightGuardNotification(FlashlightGuard* self, s32 code, void* req)
{
    HandleAgentNotification(self, code, (AgentNotification*)req);
    if (code == 7) {
        if (req == self->statePlayer) {
            self->searchClipCount++;
        }
    }
}

// Freezes or unfreezes the collider; freezing also releases the agent's sound level.
void SetFlashlightGuardFrozen(FlashlightGuard* self, s32 p)
{
    SetColliderFrozen(self, p);
    if (p != 0) {
        ReleaseSoundLevel((SoundLevelEntry*)self->soundLevel);
        self->soundLevel = 0;
    }
}
