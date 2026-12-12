// SPDX-License-Identifier: CC0-1.0
// The file from 0x1E9B30 to 0x1EA408 (its .data from 0x275C18): the background memory checksum
// (StepMemoryChecksum) and the world's update each frame (UpdateWorld and its lists of objects).
// The range 0x1E88D0 to 0x1F2758 has one static initializer, warp_menu.cpp's at its end, and retail
// shows no padding or other file edge inside it, so it could have been one file; it is cut by role,
// and each cut is a choice (matching/docs/AGENT_WORKFLOW.md, "Finding and proving a file"). Its
// start could lie from 0x1E98E8 to 0x1E9B30 (element_stack.cpp says why). Its last data (the world
// value's ramps) is read by StepWorldValueTowardTarget, which ends at 0x1EA118, and Mz. Ruby's
// first from 0x1EB460, while the math helpers' data between them is read only by other files, so
// its end could lie from 0x1EA118 to 0x1EB460; it is where the math helpers begin. Its name is
// ours, after the world's update.
#include "common.h"
#include "crc32.h"
#include "list_iter.h"
#include "globals.h"
#include "game_clock.h"
#include "pad_record.h"
#include "functions/anim_record.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/effect_spawner.h"
#include "functions/sound_system.h"
#include "functions/world_contacts.h"
#include "functions/game_progress.h"
#include "functions/placed_object.h"
#include "functions/switched_collider.h"
#include "functions/world.h"
#include "functions/world_update.h"
#include "functions/math_helpers.h"

// Other files' data.
extern u32* g_memoryChecksumCursor;
extern s32 g_memoryChecksumRemaining;
extern u32 g_memoryChecksumValue;
extern u8 g_memoryChecksumLength[];
extern u32 g_crc32Table[];

// The background memory checksum (StepMemoryChecksum): each pass starts one word past 0x100000,
// where the executable is loaded, and takes this many words a frame.
#define MEMORY_CHECKSUM_START ((u32*)(CODE_START_ADDRESS + 4))
#define MEMORY_CHECKSUM_WORDS_PER_FRAME 32

// One byte of the memory checksum's CRC-32 through g_crc32Table.
struct Crc32 {
    static u32 Step(u32 h, u8 b) { return g_crc32Table[(h ^ b) & 0xFF] ^ (h >> 8); }
};

// An object of the world's lists at 0x78, 0x1B70 and 0x1C30 as UpdateWorldStepLists walks them: the
// slot at 0x7C of the first list's objects is called with the frame time.
struct ListedObject;
struct ListedObjectVt {
    u8 pad0[0x7C];
    void (*update)(ListedObject*, s32, f32);
};
struct ListedObject { ListedObjectVt* vtbl; };

struct BeginNodeWalk {
    static void Of(ListFrame* it, ObjectList* list)
    {
        it->list = list;
        it->link = (u8*)list;
        it->offset = list->offset;
        ListFrame* prev = g_activeListFrames;
        g_activeListFrames = it;
        it->prev = prev;
    }
};

struct NextNode {
    static ListedObject* Of(ListFrame* it)
    {
        ListedObject* obj = *(ListedObject**)it->link;
        it->link = (u8*)obj + it->offset;
        return obj;
    }
};

struct EndNodeWalk {
    static void Of(ListFrame* it) { g_activeListFrames = it->prev; }
};

struct BeginByteWalk {
    static void Of(ListFrame* it, ObjectList* list)
    {
        it->list = list;
        it->link = (u8*)list;
        it->offset = list->offset;
        it->prev = g_activeListFrames;
        g_activeListFrames = it;
    }
};

struct NextByte {
    static u8* Of(ListFrame* it)
    {
        u8* obj = *(u8**)it->link;
        it->link = obj + it->offset;
        return obj;
    }
};

struct EndByteWalk {
    static void Of(ListFrame* it)
    {
        g_activeListFrames = it->prev;
    }
};

struct NextActor {
    static UpdatedObject* Of(ListFrame* it)
    {
        UpdatedObject* obj = *(UpdatedObject**)it->link;
        it->link = (u8*)obj + it->offset;
        return obj;
    }
};

struct BeginActorWalk {
    static void Of(ListFrame* it, UpdatedObjectList* list)
    {
        it->list = (ObjectList*)list;
        it->link = (u8*)list;
        it->offset = list->offset;
        it->prev = g_activeListFrames;
        g_activeListFrames = it;
    }
};

RampProfile g_worldValueFallRamp = { 2.0f, 0.0f, 0.1f, 0.0f };
f32 g_worldValueRiseRamp[3] = { 1.0f, 0.0f, 0.1f };
s32 g_memoryChecksumFailed = 0;

// Once a frame (from UpdateWorldDeltaLists): a little more of a background CRC-32 check of the
// game's code in main memory. Each pass starts at MEMORY_CHECKSUM_START (unless an earlier pass has
// failed) and covers g_memoryChecksumLength bytes, MEMORY_CHECKSUM_WORDS_PER_FRAME words a frame; a
// pass that ends with a non-zero CRC marks the check failed [inference: the image carries the
// value that brings an untouched CRC to 0].
void StepMemoryChecksum(void)
{
    if (g_memoryChecksumFailed == 0) {
        if (g_memoryChecksumRemaining == 0) {
            g_memoryChecksumCursor = MEMORY_CHECKSUM_START;
            g_memoryChecksumRemaining = (s32)g_memoryChecksumLength;   // a linker symbol whose address is the byte count
            g_memoryChecksumValue = CRC32_INITIAL;
        }
    }
    if (g_memoryChecksumRemaining == 0) {
        return;
    }
    u32* cursor = g_memoryChecksumCursor;
    s32 bytesLeft = g_memoryChecksumRemaining;
    u32 crc = g_memoryChecksumValue;
    // Fold this frame's words into the running CRC, low byte first.
    for (s32 i = 0; i < MEMORY_CHECKSUM_WORDS_PER_FRAME && bytesLeft > 0; i++) {
        u32 word = *cursor;
        bytesLeft -= 4;
        cursor++;
        crc = Crc32::Step(crc, word);
        crc = Crc32::Step(crc, word >> 8);
        crc = Crc32::Step(crc, word >> 16);
        crc = Crc32::Step(crc, word >> 24);
    }
    g_memoryChecksumCursor = cursor;
    g_memoryChecksumValue = crc;
    g_memoryChecksumRemaining = bytesLeft;
    if (bytesLeft == 0 && crc != 0) {
        g_memoryChecksumFailed = 1;
    }
}

// The world update's frame-time half (UpdateWorld, when the frame has time): the memory checksum
// step, the controlled object's control slot (with the real pad when PAD_ROUTING_PLAYER gives it
// the pad: Sly, or what he drives), the groups woken or frozen (UpdateWorldObjectLists), then the
// awake roots' object trees, the animation players and the level ramps that run on frame time,
// then the delayed messages, the sound emitters and the queued calls.
void UpdateWorldDeltaLists(World* self, f32 dt)
{
    StepMemoryChecksum();
    SwitchedCollider* controlled = (SwitchedCollider*)GetActiveSwitchedCollider();
    if (controlled != 0) {
        const SwitchedColliderDescriptor* desc = controlled->desc05();
        if (desc->control != 0) {
            PadRecord* pad;
            if (g_padRouting & PAD_ROUTING_PLAYER)
                pad = &g_padRecord;
            else
                pad = &g_blankPadRecord;
            desc->control(controlled, dt, pad);
        }
    }
    UpdateWorldObjectLists(self);
    {
        ListFrame walk;
        BeginByteWalk::Of(&walk, (ObjectList*)&self->activeRoots);
        for (u8* tree = NextByte::Of(&walk); tree != 0; tree = NextByte::Of(&walk)) {
            UpdateObjectTree(tree, dt);
        }
        EndByteWalk::Of(&walk);
    }
    {
        ListFrame walk;
        BeginByteWalk::Of(&walk, &self->animationPlayers);
        for (u8* player = NextByte::Of(&walk); player != 0; player = NextByte::Of(&walk)) {
            UpdateAnimationPlayer((AnimationPlayer*)player, dt);
        }
        EndByteWalk::Of(&walk);
    }
    {
        ListFrame walk;
        BeginByteWalk::Of(&walk, &self->worldClockNodes);
        for (u8* node = NextByte::Of(&walk); node != 0; node = NextByte::Of(&walk)) {
            StepObjectLevelRamp((WorldObjectNode*)node, dt);
        }
        EndByteWalk::Of(&walk);
    }
    DispatchDelayedMessages(self);
    UpdateSoundEmitters();
    RunQueuedCalls(self);
}

// Once a frame, after UpdateWorldDeltaLists: every part of every updated object saves its position
// as its previous one (descriptor slot 17), except a part whose swept contact hit last frame
// (collider flag bit 53, set by the contact sweep), which keeps the position it was swept from;
// the bit is cleared either way.
void UpdateUnflaggedParts(World* self)
{
    ListFrame unused;
    Collider* object = (Collider*)self->updatedObjects.head;
    if (object != 0) {
        do {
            Collider* part = (Collider*)object->parts.head;
            if (part != 0) {
                do {
                    if ((part->colliderFlags & COLLIDER_FLAG_SWEPT_CONTACT) == 0) {
                        ((ColliderDescriptor*)part->desc)->savePreviousPosition(part);
                    }
                    part->colliderFlags &= ~COLLIDER_FLAG_SWEPT_CONTACT;
                    part = (Collider*)part->partLink.next;
                } while (part != 0);
            }
            object = (Collider*)object->updatedLink.next;
        } while (object != 0);
    }
}

// The world update's step-clock half (UpdateWorld, first; nothing when the step is 0): the object
// trees, animation players and level ramps that run on the step clock, then each stepped root
// object's update slot, then the queued calls.
void UpdateWorldStepLists(World* self, f32 dt)
{
    if (dt == 0.0f) return;
    ListFrame walk;
    BeginNodeWalk::Of(&walk, &self->steppedRootObjects);
    for (ListedObject* obj = NextNode::Of(&walk); obj; obj = NextNode::Of(&walk)) UpdateObjectTree(obj, dt);
    EndNodeWalk::Of(&walk);
    BeginNodeWalk::Of(&walk, &self->listedAnimationPlayers);
    for (ListedObject* obj = NextNode::Of(&walk); obj; obj = NextNode::Of(&walk)) UpdateAnimationPlayer((AnimationPlayer*)obj, dt);
    EndNodeWalk::Of(&walk);
    BeginNodeWalk::Of(&walk, &self->stepClockNodes);
    for (ListedObject* obj = NextNode::Of(&walk); obj; obj = NextNode::Of(&walk)) StepObjectLevelRamp((WorldObjectNode*)obj, dt);
    EndNodeWalk::Of(&walk);
    BeginNodeWalk::Of(&walk, &self->steppedRootObjects);
    for (ListedObject* obj = NextNode::Of(&walk); obj; obj = NextNode::Of(&walk)) obj->vtbl->update(obj, 0, dt);
    EndNodeWalk::Of(&walk);
    RunQueuedCalls(self);
}

// Once a frame (UpdateWorld, on the step clock): eases the world's value toward its target, with
// the falling ramp profile on the way down and the rising one on the way up.
void StepWorldValueTowardTarget(World* self, f32 dt)
{
    f32 value = self->value;
    f32 target = self->valueTarget;
    if (target < value) {
        self->value = ApproachValueWithRamp(value, target, dt, &g_worldValueFallRamp, 0);
    } else if (value < target) {
        self->value = ApproachValueWithRamp(value, target, dt, (RampProfile*)g_worldValueRiseRamp, 0);
    }
}

// Once a frame, from the main loop through the world's class slot: the world's update. It reads
// the game clock itself (dt, its argument, is not read). Two clocks drive it: the step-clock lists
// take g_gameClock.step and so run while paused (the root objects on their own frame-step clock,
// the listed objects' animation players, the step-clock level ramps); the work of step 2 below
// takes g_gameClock.dt and is skipped while it is 0. In order:
//   1. the step-clock lists (UpdateWorldStepLists);
//   2. with game time: the frame-time lists (UpdateWorldDeltaLists: the checksum step, the
//      controlled object's control slot with the routed pad, the groups woken or frozen by their
//      distance to the camera, the awake object trees, animation players and level ramps, delayed
//      messages, sound emitters, queued calls); the parts' previous positions; the first contact
//      pass and collision solve; each updated object's update slot; the second contact pass and
//      solve; the rest count of each awake root (World::activeRoots); each updated object's
//      post-update; the delayed script calls, queued calls and animators;
//   3. every frame, paused or not: the active follower hears of it, the ended animation players
//      are released, the camera updates and the world's value eases toward its target.
// Objects sleep in two ways: a group away from the camera (no member in the camera's area within
// its fade distance, unless one is forced on) is frozen and leaves the awake and updated lists
// (UpdateGroupsNearCamera); an awake root at rest two frames in a row is no longer stepped, nor its
// group solved if all of it rests, in the collision solve's first pass (ProcessColliderGroups),
// until something moves it and clears its count (ResetRootRestFrames).
void UpdateWorld(World* self, f32 dt)
{
    ListFrame walk;
    UpdateWorldStepLists(self, g_gameClock.step);
    if (g_gameClock.dt != 0.0f) {
        UpdateWorldDeltaLists(self, g_gameClock.dt);
        UpdateUnflaggedParts(self);
        UpdateWorldContacts(self, 0);
        ProcessColliderGroups(self, 1, g_gameClock.dt);
        // Each object's update, then the contacts it causes.
        BeginActorWalk::Of(&walk, &self->updatedObjects);
        for (UpdatedObject* obj; (obj = NextActor::Of(&walk)) != 0;) {
            if (obj->vtable->update != 0) {
                obj->vtable->update(obj, g_gameClock.dt);
            }
        }
        g_activeListFrames = walk.prev;
        UpdateWorldContacts(self, 1);
        ProcessColliderGroups(self, 6, g_gameClock.dt);
        // Count up to two frames that each awake root spends at rest; motion resets it.
        BeginActorWalk::Of(&walk, &self->activeRoots);
        for (UpdatedObject* obj; (obj = NextActor::Of(&walk)) != 0;) {
            if (obj->restFrames < 2) {
                if (IsObjectTreeAtRest(obj) != 0) {
                    obj->restFrames++;
                } else {
                    ResetRootRestFrames((PlacedObject*)obj);
                }
            }
        }
        g_activeListFrames = walk.prev;
        // Each object's post-update, and its touching parts when it tracks them (top flag bit).
        BeginActorWalk::Of(&walk, &self->updatedObjects);
        for (UpdatedObject* obj; (obj = NextActor::Of(&walk)) != 0;) {
            obj->vtable->post(obj);
            if (obj->flags & COLLIDER_FLAG_TRACKS_TOUCHING) {
                UpdateTouchingParts((Collider*)obj);
            }
        }
        g_activeListFrames = walk.prev;
        RunDueDelayedScriptCalls(self, g_gameClock.dt);
        RunQueuedCalls(self);
        StepAnimators(g_gameClock.dt);
    }
    NotifyWorldActiveFollower(self);
    // Release the animation players that ended this frame.
    BeginActorWalk::Of(&walk, &self->endedAnimationPlayers);
    for (UpdatedObject* obj; (obj = NextActor::Of(&walk)) != 0;) {
        ReleaseWorldListEntry(obj);
    }
    g_activeListFrames = walk.prev;
    UpdateCamera(g_camera, 1, g_gameClock.dt);
    StepWorldValueTowardTarget(self, g_gameClock.step);
}
