// SPDX-License-Identifier: CC0-1.0
// The source file from 0x198980 to 0x19D410, built whole (config/us/files.tsv): one file between
// two exact edges, which could be several. It holds the object sets (class 0x2C) and the
// classes built on them (0x2D, 0x2E), classes 0x5C and 0x5D, class 0x17, class 0x71, the object
// gatherer (class 0x41), class 0x7C and class 0x8B with the VU0 helpers only it and
// TrackAimTargetObject/TrackAimTargetPoint call. Its .rodata (0x24C870 to 0x24C930) is the jump tables of
// ControlVaultDials, UpdateObjectGatherer and SetObjectGathererState and the FLT_MAX literal of
// InitRail; its .data (0x26A910 to 0x26ABF0) is the globals below, all initialised. Its name
// is ours, after its largest family, the object gatherer (class 0x41); none of its families names
// the whole.
#include "common.h"
#include "flag_table.h"
#include "assist_controller.h"
#include "game_clock.h"
#include "player_state.h"
#include "switched_collider.h"
#include "object_set.h"
#include "object_gatherer.h"
#include "path_curve_object.h"
#include "state_walker_object.h"
#include "state_walker_group.h"
#include "effect_owner.h"
#include "effect_spawner.h"
#include "aim_blend_grid.h"
#include "world.h"
#include "effect.h"
#include "list_iter.h"
#include "globals.h"
#include "game_progress.h"
#include "object_message.h"
#include "object_event.h"
#include "object_link.h"
#include "camera.h"
#include "packet_writer.h"
#include "screen_element.h"
#include "step_sequence.h"
#include "pad_record.h"
#include "asm_func.h"
#include "vu0.h"
#include "shapes.h"
#include "object_finder.h"
#include "list_walk.h"
#include "memory_card.h"
#include "functions/base_object.h"
#include "functions/blend_animation.h"
#include "functions/buffered_stream.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/effect.h"
#include "functions/effect_spawner.h"
#include "functions/flagged_object.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/memory_card.h"
#include "functions/object_gatherer.h"
#include "functions/on_off_object.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/player_mode.h"
#include "functions/pooled_object.h"
#include "functions/pose_source.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/warp_menu.h"
#include "functions/sound_system.h"

// A descriptor slot called by its index (the slots past class 0x01's, whose types the
// descriptors give differently).
typedef s32 (*SlotTest)(void* self);
typedef void (*SlotFn)(void* self);
typedef void (*SlotFnInt)(void* self, s32 a);

// A cell of the grid FindNearestAcceptedPointOnSegment finds a point in: the indices of its four corners in the
// point table at 0xA8 and the record table at 0xC4.
struct GridCell { s32 corner[4]; };

// A list walk's frame (as ListFrame), pushed by its constructor.
struct ListWalkFrame {
    s32 list; s32 cursor; s32 link; s32 prev;
    ListWalkFrame(ObjectList* l) {
        cursor = (s32)l;
        list = (s32)l;
        link = l->offset;
        prev = *(s32*)&g_activeListFrames;
        *(s32*)&g_activeListFrames = (s32)this;
    }
};

// A list walk's frame (as ListFrame) that pushes itself and pops itself when it goes.
struct ListWalker {
    ObjectList *list;
    s32 *cur;
    s32 step;
    ListWalker *prev;
    ListWalker(ObjectList *l)
    {
        list = l;
        cur = (s32 *)&l->head;
        step = l->offset;
        prev = ((ListWalker*)g_activeListFrames);
        g_activeListFrames = (ListFrame*)this;
    }
    ~ListWalker() { g_activeListFrames = (ListFrame*)prev; }
    s32 Next()
    {
        s32 n = *cur;
        cur = (s32 *)(n + step);
        return n;
    }
};

extern FlagTable g_flagTable;   // flagged_object.cpp defines it as two byte arrays: retail's two labels
extern s32 D_00270454;
extern s32 g_memoryChecksumFailed;

Mat4A MultiplyMatrices(const Mat4A& a, const Mat4A& b);

// The file's .data, in retail's order. g_objectSetPushSpeed and g_objectSetLiftSpeed are read by the VU0 function
// UpdateObjectSet, g_clueBottleReachRadius by UpdateClueBottle, g_gathererTurnRamp and g_gathererApproachCurve by StepObjectGatherer and
// UpdateObjectGatherer.
f32 g_objectSetPushSpeed = 100.0f;
f32 g_objectSetLiftSpeed = 0.0f;
ObjectLink g_stateWalkerObjectLoadLinks[1] = { { 0x0, 0x22B, 0x2D0 } };
ObjectLink g_stateWalkerObjectStartLinks[1] = { { 0x0, 0x22D, 0x2D8 } };
ObjectLink g_stateWalkerGroupLoadLinks[1] = { { 0x0, 0x22C, 0x2D4 } };
ObjectLink g_clueBottleLinks[1] = { { 0x0, 0x339, 0x5BC } };
f32 g_clueBottleSpinRange[2] = { 0.8f, 1.2f };
f32 g_clueBottleBobJitterRange[2] = { 0.9f, 1.1f };
f32 g_clueBottleReachRadius = 300.0f;
T219C_Params g_clueBottleEffectParams = { { 0.85f, 0.75f, 100.0f, 0.0f, 1.0f, -3.0f, 0.0f, 0.0f, -1.0f, 2.0f, 0.0f, 0.0f, 1.0f, 3.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, -1.2f, 0.25f, 0.0f }, (void (*)(void*))RecordClueBottleFound };
s32 g_vaultRewardTable[28] = { 2, 4, 8, 16, 65536, 32, 64, 128, 256, 512, 131072, 1024, 2048, 8192, 4096, 16384, 32768, 0, 0, 0, 0, 0, 0, 268435456, 536870912, 1073741824, (-2147483647 - 1), 1 };
// The links StartVault resolves for a Vault, and two words after them that retail's label
// holds as zeros (the label runs to the next table, g_objectGathererLoadLinks; nothing reads them).
struct VaultLinkTable { ObjectLink e[26]; s32 end[2]; };
VaultLinkTable g_vaultLinks = { {
    { 0, 0x376, 0x610 }, { 0, 0x37C, 0x618 }, { 4, 0x377, 0x61C }, { 4, 0x378, 0x628 }, { 4, 0x379, 0x634 }, { 6, 0x3A2, 0x768 }, { 6, 0x3A4, 0x76C }, { 6, 0x3A5, 0x770 }, { 6, 0x3A6, 0x774 }, { 6, 0x3A7, 0x77C }, { 6, 0x3A8, 0x780 }, { 6, 0x3A9, 0x784 }, { 6, 0x3AB, 0x788 }, { 6, 0x3AC, 0x78C }, { 6, 0x3AD, 0x790 }, { 6, 0x3AE, 0x794 }, { 6, 0x3AF, 0x798 }, { 6, 0x3B0, 0x79C }, { 6, 0x3B1, 0x7A0 }, { 6, 0x3B2, 0x7A4 }, { 6, 0x3B3, 0x7A8 }, { 6, 0x3B4, 0x7C4 }, { 6, 0x3B5, 0x7C8 }, { 6, 0x3B6, 0x7CC }, { 6, 0x3B7, 0x7D0 }, { 6, 0x3D8, 0x7D4 } }, { 0, 0 } };
ObjectLink g_objectGathererLoadLinks[1] = { { 0x0, 0x268, 0x5EC } };
ObjectLink g_objectGathererStartLinks[1] = { { 0x4, 0x267, 0x5FC } };
f32 g_gathererTurnRamp[4] = { 12.0f, 0.0f, 0.12f, 0.0f };
f32 g_gathererApproachCurve[4] = { 500.0f, 1.0f, 0.0f, 0.0f };
s32 D_0026ABD0[2] = { 0x130, 0x132 };
s32 D_0026ABD8[2] = { 2, 0 };
s32 D_0026ABE0[4] = { 0x10, 0, 0, 0 };

// Initialises the collider and sets f554 to 1.
void InitObjectSet(ObjectSet* self)
{
    InitCollider(self);
    self->activated = 1;
}

// Loads the collider and the member group, then walks the children: each child whose class flags
// include 0x40 is added to the set's found list and resolved and started.
void LoadObjectSet(ObjectSet* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    FindOrBuildMemberGroup(&self->memberGroup, self);
    ListWalkFrame fr(&self->children);
    fr.cursor = (s32)self->children.head + fr.link;
    BaseObject* p = (BaseObject*)self->children.head;
    while (p != 0) {
        if (p->desc->flags & 0x40) {
            s32 i = self->foundCount;
            self->found[i] = p;
            self->foundCount = i + 1;
            ResolveAndStartObject(p);
        }
        s32 nx = *(s32*)fr.cursor;
        fr.cursor = nx + fr.link;
        p = (BaseObject*)nx;
    }
    *(s32*)&g_activeListFrames = fr.prev;
}

// After loading, looks up each stored key and adds the objects found to the found list.
void PostLoadObjectSet(ObjectSet* self)
{
    s32 i;

    PostLoadPlacedObject(self);
    for (i = 0; i < self->keyCount; i++) {
        void* r = FindFirstObjectByIdMode4(self->world, self->keys[i], self);
        if (r != 0) {
            self->found[self->foundCount++] = r;
        }
    }
}

// Starts the placed object, then each found object: sets f558 if it has an animation event of kind
// 19, and resolves and starts it. Calls slot 3 when slot 76 says it is not ready.
void StartObjectSet(ObjectSet* self)
{
    s32 i;

    StartPlacedObject(self);
    for (i = 0; i < self->foundCount; i++) {
        void* node = self->found[i];
        if (HasAnimationEventKind19((Animation*)node)) {
            self->f558 = 1;
        }
        ResolveAndStartObject((BaseObject*)node);
    }
    if (((SlotTest*)self->desc)[76](self) == 0) {
        self->desc->removeFromParent(self);
    }
}

// Each frame while the active collider is near: the set moves to a point 100 out from its
// target, on the ground away from the set.
void UpdateObjectSet(ObjectSet* self, f32 dt)
{
    Vec4 d;
    UpdateCollider(self, dt);
    // Only while the active collider's pickup reach is on and touches the set (or it touched it
    // last frame).
    s32 held = self->contactLatched;
    self->contactLatched = 0;
    SwitchedCollider* a = (SwitchedCollider*)GetActiveSwitchedCollider();
    if (a == 0) {
        return;
    }
    if (((SlotTest*)self->desc)[76](self) != 1) {
        return;
    }
    SwitchedColliderData* r = &a->data;
    if (r->pickupReachActive == 0) {
        return;
    }
    if (r->pickupReachObject == 0) {
        return;
    }
    if (held == 0) {
        f32 reach = r->pickupReachRadius + self->reachBonus;
        u128 e = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(r->pickupReachObject->worldPos));
        s32 far = reach * reach <= Vu0::ToFloatMoved(Vu0::Dot(e, e));
        if (far) {
            return;
        }
    }
    // Fly off: away from the collider and up, at its speed, then collect.
    self->desc->reparent(self, 0);
    Vu0::Q(d) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(r->pickupReachObject->worldPos));
    d.z = 0.0f;
    u128 base = Vu0::Q(r->pickupReachObject->velocity);
    u128 out = Vu0::ScalarAt(g_objectSetPushSpeed);
    Vu0::Q(d) = Vu0::MulAddX2(base, Vu0::NormalizeOr(Vu0::Q(d), Vu0::Q(g_zeroVector)), out, Vu0::Q(g_unitZVector), Vu0::ScalarAt(g_objectSetLiftSpeed));
    self->desc02()->setVelocity(self, &d);
    ((SlotFn*)self->desc)[77](self);
}

// Collecting the set: calls slot 7, seeks an animation player on each found object, calls slot 78
// and triggers script event 2.
void CollectObjectSet(ObjectSet* self)
{
    SlotFn fn = ((SlotFn*)self->desc)[7];
    fn(self);
    s32 i = self->foundCount;
    i--;
    for (; i >= 0; i--) {
        (void)FindOrCreateSeekedAnimationPlayer(self->found[i], 0, 1, 0, 0.0f, 1.0f);
    }
    ((SlotFn*)self->desc)[78](self);
    (void)TriggerScriptEvent(self, 2, 0, 0);
}

// Sends message kind 1, naming this set, to its member group's object, if there is one.
void NotifyObjectSetTarget(ObjectSet* self)
{
    BaseObject* t = (BaseObject*)self->memberGroup;
    if (t != 0) {
        SlotMessage msg;
        msg.kind = 1;
        msg.owner = self;
        t->desc->receiveMessage(t, &msg);
    }
}

// 0 when the set is not attached, else 1 when f554 is set and 2 when not.
s32 GetObjectSetActivationState(ObjectSet* self)
{
    if (IsObjectAttached(self)) {
        return (self->activated != 0) ? 1 : 2;
    }
    return 0;
}

// Appends a key to the set's list of keys.
void AddObjectSetKey(ObjectSet* queue, s32 item)
{
    queue->keys[queue->keyCount++] = item;
}

// Passes the notification on. For kind 5 it marks the found entry the message names, and when the
// message is the player's state animation player it tells the player (slot 24) and sets done598.
void HandleObjectSetNotification(ObjectSet* self, s32 msg, ObjectMessage* m)
{
    (void)HandlePlacedObjectNotification(self, msg, m);
    if (msg == 5) {
        for (s32 i = 0; i < self->foundCount; i++) {
            if (m->key == (s32)self->found[i]) {
                self->marks588[i] = 1;
            }
        }
        Player* g = g_player;
        if (g != 0) {
            if (m == g->stateAnimPlayer) {
                g->desc->removeListener(g, self);
                self->done598 = 1;
            }
        }
    }
}

// Allows contact with objects of kind 8 or 0x3B only.
s32 TestObjectSetMayContact(ObjectSet* self, void* obj)
{
    if (IsObjectOfKind((BaseObject*)obj, 8) != 0 || IsObjectOfKind((BaseObject*)obj, 0x3B) != 0) {
        return 1;
    }
    return 0;
}

// Sets f59C when the active switched collider's collider is a descendant of one end of the contact
// pair (the one that is not idx).
void LatchObjectSetContact(ObjectSet* self, BodyContact* elems, s32 idx)
{
    SwitchedColliderData* r = GetActiveSwitchedColliderData();
    if (r->pickupReachObject == 0) return;
    {
        s32 one = 1;
        ContactEnd03* e = (ContactEnd03*)((u8*)elems + ((one - idx) << 6));
        if (IsObjectDescendantOf(e->part, r->pickupReachObject) != 0) {
            self->contactLatched = one;
        }
    }
}

// Initialises the object set and takes a free index in the flag table.
void InitFlaggedObjectSet(FlaggedObjectSet* self)
{
    InitObjectSet(self);
    self->flagIndex = TakeFlagTableIndex(&g_flagTable);
}

// Copies the collider but keeps this set's own flag index.
void CopyFlaggedObjectSet(FlaggedObjectSet* obj, FlaggedObjectSet* src)
{
    s32 value = obj->flagIndex;
    CopyCollider(obj, src);
    obj->flagIndex = value;
}

// Gives the object set's activation state, but 0 where the state is 1 and its flag table bit is
// set.
s32 GetFlaggedObjectSetActivationState(FlaggedObjectSet* self)
{
    s32 r = GetObjectSetActivationState(self);
    if (r == 1) {
        r = TestFlagTableBit(&g_flagTable, self->flagIndex) ? 0 : r;
    }
    return r;
}

// Sets the set's bit in the flag table and collects it.
void CollectFlaggedObjectSet(FlaggedObjectSet* self)
{
    SetFlagTableBit(&g_flagTable, self->flagIndex);
    CollectObjectSet(self);
}

// Loads the placed object and resolves its load links.
void LoadStateWalkerObject(StateWalkerObject* self, BufferedStream* stream)
{
    LoadPlacedObject(self, stream);
    ResolveObjectLinks(self, 1, g_stateWalkerObjectLoadLinks);
}

// Starts the placed object and resolves its start links.
void StartStateWalkerObject(StateWalkerObject* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 1, g_stateWalkerObjectStartLinks);
}

// Loads the placed object and resolves its load links.
void LoadStateWalkerGroup(StateWalkerGroup* self, BufferedStream* stream)
{
    LoadPlacedObject(self, stream);
    ResolveObjectLinks(self, 1, g_stateWalkerGroupLoadLinks);
}

// Starts the placed object, then gathers its walker objects (id 1 of kind 0x5C, and those named by
// its ids, up to 8), and starts a state walker for each one and for itself, all moving to key 0x22F
// if the level record has its flag mask set, 0x22E otherwise.
void StartStateWalkerGroup(StateWalkerGroup* self)
{
    StartPlacedObject(self);
    self->objectCount = GatherObjectsById(self->world, 1, 0x5C, self, 8, self->objects);
    s32 i;
    StateWalkerObject* e;
    for (i = 0; i < self->idCount; i++) {
        e = (StateWalkerObject*)FindFirstObjectById(self->world, 4, self->ids[i], self);
        if (e != 0) {
            u32 k = self->objectCount;
            if (k < 8) {
                self->objects[k] = (void*)e;
                self->objectCount = k + 1;
            }
        }
    }
    s32 startState = (g_currentEpisode->flags & self->flagMask) ? 0x22F : 0x22E;
    for (i = 0; i < self->objectCount; i++) {
        e = (StateWalkerObject*)self->objects[i];
        e->walker = CreateStateWalker((StateGraph*)e->stateGraph, e, -1, 0);
        SetStateWalkerTarget((StateWalker*)e->walker, startState);
    }
    self->walker = CreateStateWalker((StateGraph*)self->graph, self, -1, 0);
    SetStateWalkerTarget((StateWalker*)self->walker, startState);
}

// Sets the group's mask to the single bit number bit + 1.
void SetStateWalkerGroupMaskBit(StateWalkerGroup* flags, u32 bit)
{
    flags->flagMask = 1 << (bit + 1);
}

// Appends an id to the group (at most 8).
void AddStateWalkerGroupId(StateWalkerGroup* queue, void* item)
{
    u32 count = queue->idCount;
    if (count < 8) {
        queue->ids[count] = (s32)item;
        queue->idCount = count + 1;
    }
}

// Left with an integer: QueueWalkerActivationOnPlayer takes the walker as an s32.

void QueueWalkerActivationOnPlayer(StateWalkerGroup* group)
{
    if (g_player != 0) {
        (void)QueuePlayerWalkerActivation(g_player, group);
    }
}

// Initialises a clue bottle: the object set, and the next number among the level's bottles.
void InitClueBottle(ClueBottle* obj)
{
    InitObjectSet(obj);
    obj->bottleNumber = obj->world->clueBottleCount++;
}

// Loads the object set and resolves its links, then collects the keyframe objects numbered 0x318 up
// to 0x337 (stopping at the first missing one), starting each.
void LoadClueBottle(ClueBottle* self, BufferedStream* stream)
{
    LoadObjectSet(self, stream);
    s32 i = 0x318;
    ResolveObjectLinks(self, 1, g_clueBottleLinks);
    self->keyframes = AllocateFrontMemory(0x80);
    while (i < 0x338) {
        void* r = FindFirstObjectById(self->world, 1, i, self);
        if (r == 0) {
            break;
        }
        s32 count = self->keyframeCount;
        i++;
        ((void**)self->keyframes)[count] = r;
        self->keyframeCount = count + 1;
        ResolveAndStartObject((BaseObject*)r);
    }
}

// Copies the collider but keeps this bottle's own number.
void CopyClueBottle(ClueBottle* obj, ClueBottle* src)
{
    s32 value = obj->bottleNumber;
    CopyCollider(obj, src);
    obj->bottleNumber = value;
}

// Starts a clue bottle: a random spin (either way) and bob; a bottle the level record says is found
// is turned off. While the running code checksum has failed (g_memoryChecksumFailed), a found bottle
// is lost again one time in five: its bit is cleared.
void StartClueBottle(ClueBottle* self)
{
    s32 neg;
    s32 one;
    f32 r;

    // A random spin rate and direction, and a jittered bob.
    StartObjectSet(self);
    self->spinAngle = RandomFloatInRange(-3.14159274f, 3.14159274f);
    self->spinSpeed = RandomFloatInRange(g_clueBottleSpinRange[0], g_clueBottleSpinRange[1]);
    if (RandomIntInRange(0, 1) != 0) {
        self->spinSpeed = -self->spinSpeed;
    }
    neg = -1;
    one = 1;
    r = RandomFloatInRange(g_clueBottleBobJitterRange[0], g_clueBottleBobJitterRange[1]);
    self->halfCycle = self->halfCycle * r;
    self->cycleTime = RandomFloatInRange(0.0f, self->halfCycle + self->halfCycle);

    {
        s32 bit = self->bottleNumber;
        s32 mask = one << (bit & 7);
        if (g_currentLevel->clueBottleBits[bit / 8] & mask) {
            self->desc->removeFromParent(self);
        }
    }

    // A failed code checksum quietly loses found bottles.
    if (g_memoryChecksumFailed != 0) {
        if (RandomIntInRange(0, 100) < 20) {
            LevelRecord* d = g_currentLevel;
            s32 bit = self->bottleNumber;
            s32 mask = one << (bit & 7);
            if (d->clueBottleBits[bit / 8] & mask) {
                d->clueBottleBits[bit / 8] = d->clueBottleBits[bit / 8] & ~mask;
                d->clueBottlesFound--;
            }
            self->desc->removeFromParent(self);
        }
    }
}

// Slot 17 of the clue bottle (class 0x2E): the object set's update; with vault reward bit 0x20000
// a bottle within g_clueBottleReachRadius of the pickup reach is collected unless it moves away.
// The reach test reads the target's position at the use (*(const u128*)&...), not through Q's
// reference: the reference's address is a pseudo that CSE then reuses for the &target->worldPos
// passed after the test, where retail forms it afresh (docs/TOOLCHAIN.md, "CSE").
void UpdateClueBottle(ClueBottle* self, f32 dt)
{
    Vec4 first;
    Vec4 second;
    UpdateObjectSet(self, dt);
    if ((GetUsableVaultRewards() & 0x20000) == 0) {
        return;
    }
    if (((SlotTest*)self->desc)[76](self) != 1) {
        return;
    }
    SwitchedColliderData* data = GetActiveSwitchedColliderData();
    if (data->pickupReachActive == 0) {
        return;
    }
    PlacedObject* target = data->pickupReachObject;
    if (target == 0) {
        return;
    }
    u128 gap = Vu0::Sub(*(const u128*)&target->worldPos, Vu0::Q(self->worldPos));
    if (g_clueBottleReachRadius * g_clueBottleReachRadius < Vu0::ToFloatMoved(Vu0::Dot(gap, gap))) {
        return;
    }
    ComputeObjectMotionInFrame(target, 0, &target->worldPos, &first, 0, 0, 0);
    ComputeObjectMotionInFrame(self, 0, &self->worldPos, &second, 0, 0, 0);
    u128 rel = Vu0::Sub(Vu0::Q(second), Vu0::Q(first));
    u128 away = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(data->pickupReachObject->worldPos));
    u128 dir = Vu0::NormalizeOrMoved(away, Vu0::Q(g_zeroVector));
    if (Vu0::ToFloat(Vu0::Dot(rel, dir)) > -50.0f) {
        ((SlotFn*)self->desc)[77](self);
    }
}

// Records a clue bottle found (the end of its collect effect): its bit and the count in the level
// record, once. The first bottle ever and the last bottle of a level each start a sequence once
// (0x348 and 0x34A, remembered in GameProgress::optionFlags 1 and 4) [inference: Bentley's lines],
// and the last one plays sound 0x6A.
void RecordClueBottleFound(ClueBottle* self)
{
    f32 zf;
    LevelRecord* ctx = g_currentLevel;
    zf = 0.0f;
    // Mark the bottle found, once.
    s32 n = self->bottleNumber;
    u8* p = ctx->clueBottleBits;
    s32 byte = n / 8;
    p += byte;
    s32 b = *p;
    s32 mask = 1 << (n & 7);
    if ((b & mask) == 0) {
        *p = (u8)(b | mask);
        ctx->clueBottlesFound++;
    }
    // The first bottle ever found and a level's last bottle each start their scene once; the last
    // also plays its sound.
    s32 count = g_currentLevel->clueBottlesFound;
    s32 sequenceId = -1;
    s32 optionFlag = 0;
    if (((g_saveData->optionFlags ^ 1) & 1) != 0) {
        if (count > 0) {
            sequenceId = 0x348;
            optionFlag = 1;
        }
    } else if ((g_saveData->optionFlags & 4) == 0) {
        if (count < g_currentWorld->clueBottleCount) {
            goto L980;
        }
        sequenceId = 0x34A;
        optionFlag = 4;
    }
    if (count < g_currentWorld->clueBottleCount) {
        goto L980;
    }
    StartSoundEffect(0x6A, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
L980:
    g_saveData->optionFlags = g_saveData->optionFlags | optionFlag;
    StepSequence* r = (StepSequence*)FindFirstObjectById(g_currentWorld, 1, sequenceId, 0);
    if (r != 0) {
        ChooseStepSequenceState(r);
    }
}

// Collects a clue bottle: shows the bottle counter and starts the collect effect at the bottle
// (sound 0x21 for the last one), which ends in RecordClueBottleFound, or records it at once when
// no effect is free; then collects the object set.
void CollectClueBottle(ClueBottle* self)
{
    Quad16 loc;
    CounterCaption* g = &g_clueBottleCaption;
    g->vt->show(g);
    Effect* n = CreateEffect(0x10, 0);
    if (n != 0) {
        if (g_currentLevel->clueBottlesFound + 1 >= g_currentWorld->clueBottleCount) {
            f32 z = 0.0f;
            StartSoundEffect(0x21, 0, 0, 0, 3000.0f, 300.0f, 1.0f, z, z, 0, 0);
        }
        n->source = self;
        n->params = &g_clueBottleEffectParams;
        TransformPointBetweenFrames(self, 0, &((PlacedObject*)self->anchorObject)->pos, (Vec4*)&loc);
        n->vt->init(n, &loc, 1.0f, 0);
        n->objectBits = *(s32*)&self->anchorObject;
    } else {
        RecordClueBottleFound(self);
    }
    CollectObjectSet(self);
}

// Collects the clue bottle through its slot 77 (a script function).
void CallCollectClueBottle(ClueBottle* p)
{
    ((SlotFn*)p->desc)[77](p);
}

// Marks a clue bottle found without its effect (CollectAllClueBottles): turns it off, sets its bit
// and the count (once), starts its found animations and sends script event 2.
void MarkClueBottleFound(ClueBottle* self)
{
    self->desc->removeFromParent(self);
    s32 n = self->bottleNumber;
    LevelRecord* m = g_currentLevel;
    s32 idx = n / 8;
    u8 cur = m->clueBottleBits[idx];
    s32 mask = 1 << (n & 7);
    if (!(cur & mask)) {
        m->clueBottleBits[idx] = cur | mask;
        m->clueBottlesFound = m->clueBottlesFound + 1;
    }
    s32 i = self->foundCount;
    i--;
    while (i >= 0) {
        FindOrCreateSeekedAnimationPlayer(self->found[i], 0, 1, 0, 0.0f, 1.0f);
        i--;
    }
    TriggerScriptEvent(self, 2, 0, 0);
}

// Whether the level record has this bottle found.
void GetClueBottleFound(ClueBottle* self, s32* out)
{
    s32 n = self->bottleNumber;
    s32 byte = n / 8;
    s32 bit = n & 7;
    u8 b = g_currentLevel->clueBottleBits[byte];
    s32 mask = 1;
    mask <<= bit;
    *out = (b & mask) != 0;
}

// Slot 48 of the clue bottle: the collider's pending impulse.
void ApplyClueBottlePendingImpulse(ClueBottle* self, s32 moved)
{
    ApplyColliderPendingImpulse(self, moved);
}

// When the event has flag 8 calls slot 25 and resets the collider anchors; handles the event, and
// with flag 0x10 calls slot 77 (collect).
s32 HandleClueBottleObjectEvent(ClueBottle* self, ObjectEvent* event)
{
    if (event->eventFlags & OBJECT_EVENT_FLAG_KNOCK) {
        ((SlotFnInt)((void**)self->desc)[25])(self, 0);
        SetColliderAnchors(self, 0, 0, 3, 0);
    }
    HandleObjectEvent(self, event);
    if (event->eventFlags & OBJECT_EVENT_FLAG_STRIKE) {
        ((SlotFn)((void**)self->desc)[77])(self);
    }
    return 1;
}

struct SpinFrame4 {
    Vec4 r[4];
};

struct SpinKeyframe {
    u8 pad00[0x40];
    u8 from[0x10];          // 0x40
    u8 to[0x10];            // 0x50
};

// out = a times b, row by row.
static inline void MulRotation(Mat3* out, const Mat3& a, const Mat3& b)
{
    Mat3 r;
    Vec4 x;
    Vec4 y;
    Vec4 z;
    const u128* rows = (const u128*)&a;
    u128 row0 = rows[0];
    u128 row1 = rows[1];
    u128 row2 = rows[2];
    Vu0::Q(x) = Vu0::RotateRows(row0, row1, row2, Vu0::Q(b.r[0]));
    r.r[0] = x;
    Vu0::Q(y) = Vu0::RotateRows(row0, row1, row2, Vu0::Q(b.r[1]));
    r.r[1] = y;
    Vu0::Q(z) = Vu0::RotateRows(row0, row1, row2, Vu0::Q(b.r[2]));
    r.r[2] = z;
    *out = r;
}

// Slot 36 of the clue bottle: its transform for the frame, its spin and its bob between its
// keyframe objects.
void SpinClueBottleTransform(ClueBottle* self, void* cam, void* xf)
{
    Mat3 axis;
    Mat3 turned;
    SpinFrame4 base;
    Vec4 unused;
    if (self->flags & ((u64)0x8000 << 17)) {
        return;
    }
    self->spinAngle = self->spinAngle + self->spinSpeed * g_gameClock.dt;
    BuildAxisAngleMatrix(&g_unitZVector, self->spinAngle, &axis);
    MulRotation(&turned, *&self->worldRot, axis);
    if (self->parent != 0) {
        RotateMatrixUpright(&turned, 0, &turned);
    }
    BuildPlacedObjectTransform(self, (Quad16*)xf, (ScaledTransform*)&base);
    BuildMatrixFromRotationAndTranslation(&self->worldPos, &turned, (Mat4A*)&base);
    // Bob: step back and forth through the keyframes over each cycle.
    if (self->keyframeCount > 0) {
        SpinFrame4 key;
        self->cycleTime = self->cycleTime + g_gameClock.dt;
        while (self->halfCycle + self->halfCycle <= self->cycleTime) {
            self->cycleTime = self->cycleTime - (self->halfCycle + self->halfCycle);
        }
        s32 index = (s32)((f32)self->keyframeCount * self->cycleTime / self->halfCycle);
        if (index >= self->keyframeCount) {
            s32 twice = self->keyframeCount * 2;
            s32 m = index + 1;
            index = twice - m;
        }
        SpinKeyframe* k = ((SpinKeyframe**)self->keyframes)[index];
        BuildMatrixFromRotationAndTranslation((const Vec4*)k->from, (const Mat3*)k->to, (Mat4A*)&key);
        *(Mat4A*)&base = MultiplyMatrices(*(Mat4A*)&base, *(Mat4A*)&key);
    }
    ApplyPlacedObjectTransform(self, (Camera*)cam, (ScaledTransform*)&base);
}

// The code ending in Up ("Collect All Clue Bottles in Current Level"): collects every clue bottle
// of the level (class 0x2E, up to 256), last first, turns off (slot 3) the class 0x20 object a
// bottle sits in, then shows the bottle counter.
void CollectAllClueBottles(void)
{
    void* bottles[0x100];
    s32 i = GatherObjectsById(g_currentWorld, 0x105, 0x2E, 0, 0x100, bottles) - 1;
    if (i >= 0) {
        void** bottle = (void**)(i * 4 + (s32)bottles);
        do {
            MarkClueBottleFound((ClueBottle*)*bottle);
            if (((BaseObject*)*bottle)->parent != 0) {
                if (IsObjectOfKind(((BaseObject*)*bottle)->parent, 0x20) != 0) {
                    BaseObject* holder = ((BaseObject*)*bottle)->parent;
                    holder->desc->removeFromParent(holder);
                }
            }
            i--;
            bottle--;
        } while (i >= 0);
    }
    g_clueBottleCaption.vt->show(&g_clueBottleCaption);
}

// Sets every vault reward Sly has at once: the code ending in Down ("Unlock All Thievius Raccoonus
// Pages") gives VAULT_REWARD_ALL.
void SetVaultRewards(u32 value)
{
    g_saveData->vaultRewardBits = value;
}

// Whether a vault with this reward must stay locked: it would be the last of all the vaults
// (VAULT_REWARD_ALL) while the story is not finished. Players know the last vault as the one in
// "owl dialect" that opens only after the final boss.
s32 IsLastVaultLocked(s32 reward)
{
    // VAULT_REWARD_ALL, built as retail's code does.
    s64 all = 0xF000;
    all <<= 16;
    all |= 0xFFFF;
    if ((g_saveData->vaultRewards & all) == all) {
        return 0;
    }
    if (ComputeCompletedGoals() & LEVEL_FLAG_KEY) {
        return 0;
    }
    GameProgress* save = g_saveData;
    s64 after = save->vaultRewards | reward;
    s32 locked = 1;
    if ((after & all) ^ all) {
        locked = 0;
    }
    return locked;
}

// Marks an episode (GameProgress::episodes[index], the current one for -1) and every level in it
// visited, as entering them does (EnterLevel), and sets bits 1 to 4 of the episode's flags, whose
// meaning is not shown.
void MarkEpisodeVisited(s32 index)
{
    if (index == -1) index = g_saveData->episodeIndex;
    EpisodeRecord* episode = &g_saveData->episodes[index];
    LevelRecord* level = episode->levels;
    LevelRecord* end = episode->levels + 9;
    do {
        level->flags |= LEVEL_FLAG_VISITED;
        level++;
    } while ((s32)level < (s32)end);
    episode->flags |= 0x1F;
}

// The code ending in Triangle ("Unlock All Levels"): marks all six episodes visited, and players see
// every level open. It reloads the level when the element stack's resume state is 2; what that
// state is, is not known (players report the code reloads the hideout).
void UnlockAllLevels()
{
    for (s32 i = 0; i < 6; i++) MarkEpisodeVisited(i);
    if (g_elementStack.resumeState == 2) ReloadLevel(0);
}

// Initialises a vault: the switched collider, with its trigger and extra ids unset (-1).
void InitVault(Vault* self)
{
    InitSwitchedCollider(self);
    self->triggerId = -1;
    self->extraId = -1;
}

// Starts one of the vault's dials: finds its digit object (id 0x37A), starts it and its walker on
// the given key (0x390, the digit 0).
void StartVaultDial(VaultDial* self, s32 x)
{
    self->object = FindFirstObjectById(g_currentWorld, 0x101, 0x37A, (void*)self->owner);
    ResolveAndStartObject(self->object);
    self->walker = CreateStateWalker((StateGraph*)self->object, (void*)self->owner, x, 0);
}

// Starts a vault: resolves its links, starts its three dials and its walker (key 0x384). An opened
// vault (LEVEL_FLAG_VAULT) goes to 0x38F and stays. Otherwise it finds its reaction groups' sequences
// (a random start in each) and its extra and trigger objects, becomes the world's vault and picks
// its reward: the police file in Paris (level 0x003); the episode's blueprints when two of its
// vaults are open already; else the first page of g_vaultRewardTable Sly lacks.
void StartVault(Vault* o)
{
    u32 i;
    StartPlacedObject(o);
    ResolveObjectLinks(o, 0x1A, g_vaultLinks.e);
    for (i = 0; i < 3; i++)
        StartVaultDial(&o->dials[i], 0x390);
    StateWalker* h = CreateStateWalker((StateGraph*)o->stateGraph, o, 0x384, 1);
    o->rewardIndex = -1;
    o->stateWalker = h;

    if (g_currentLevel->bits & 4) {
        SetStateWalkerTarget(h, 0x38F);
        return;
    }
    o->world->vault = o;
    // Each reaction group's lines that exist in the level, starting at a random one.
    for (s32 e = 0; e < 6; e++) {
        VaultReactionGroup* en = &o->reactionGroups[e];
        for (s32 k = 0; k < en->count; k++) {
            BaseObject* r = FindFirstObjectByIdMode4(o->world, en->keys[k], o);
            if (r) {
                en->list[en->n++] = r;
            }
        }
        if (en->n > 0)
            en->pick = RandomIntInRange(0, en->n - 1);
    }
    o->extraObject = (void*)FindFirstObjectByIdMode4(o->world, o->extraId, o);
    o->triggerObject = FindFirstObjectByIdMode4(o->world, o->triggerId, o);
    if (((BaseObject*)o->triggerObject))
        ((BaseObject*)o->triggerObject)->desc->addListener(((BaseObject*)o->triggerObject), o);
    // The reward: the police file in Paris; else this episode's blueprints when two of its vaults
    // are already open; else the first move Sly lacks.
    if (((g_saveData->episodeIndex << 8) | g_saveData->levelIndex) == 3) {
        o->reward = 1;
    } else {
        GetEpisodeBlueprintsReward((u32*)&o->reward);
        if (o->reward & 0xF000FFFFl) {
            s32 cnt = 0;
            LevelRecord* level = g_currentEpisode->levels;
            LevelRecord* end = level + 9;
            do {
                if (level->flags & LEVEL_FLAG_VAULT)
                    cnt++;
                level++;
            } while (level < end);
            if (cnt != 2)
                o->reward = 0;
            if (o->reward & 0xF000FFFFl) {
                o->rewardIndex = 0;
                goto lookup;
            }
        }
        o->reward = 2;
        if (g_saveData->vaultRewardBits & 2) {
            do {
                o->reward = o->reward << 1;
            } while ((o->reward & 0xF000FFFFl) && (g_saveData->vaultRewardBits & o->reward));
        }
        o->reward &= (s32)0xF000FFFF;
    }
    if ((o->reward & 0xF000FFFFl) == 0)
        return;
    o->rewardIndex = 0;
    // The reward's row in g_vaultRewardTable (its label and sequence), -1 when none.
lookup:
    if (g_vaultRewardTable[0] != (s32)o->reward) {
        do {
            o->rewardIndex++;
            if (o->rewardIndex >= 0x1C) {
                o->rewardIndex = -1;
                return;
            }
        } while (g_vaultRewardTable[o->rewardIndex] != (s32)o->reward);
    }
    if (o->rewardIndex >= 0x1C)
        o->rewardIndex = -1;
}

// Turning to the vault (flag set) or away from it. On: the walker goes to the first dial (0x385,
// unless already open), and the first two vaults ever queue their instructions (0x39A, 0x39B,
// remembered in GameProgress::optionFlags 8 and 0x10) before the extra object. Off: the walker
// rests (0x384), the queue is cleared, and once every vault is opened the screen fades out to
// "The Thievius Raccoonus" movie and the credits (FadeOutToGoalMovie).
void HandleVaultActivation(Vault* self, void* flag)
{
    s32 r;
    s32 flags;
    void* a;
    s32 n;

    GetStateWalkerTargetKey(self->stateWalker, &r);
    if (r == -1) {
        GetStateWalkerCurrentKey(self->stateWalker, &r);
    }
    if (flag != 0) {
        if (r != 0x38F) {
            SetStateWalkerTarget(self->stateWalker, 0x385);
        }
        ResetPadStepRepeat(&g_padRecord);
        flags = g_saveData->optionFlags;
        if ((flags & 8) == 0) {
            a = FindFirstObjectByIdMode4(g_currentWorld, 0x39A, self);
        } else {
            if ((flags & 0x10) != 0) {
                goto tail;
            }
            a = FindFirstObjectByIdMode4(g_currentWorld, 0x39B, self);
        }
        if (a != 0) {
            n = self->queueCount;
            self->queue[n] = a;
            self->queueCount = n + 1;
        }
tail:
        a = self->extraObject;
        if (a != 0) {
            n = self->queueCount;
            self->queue[n] = a;
            self->queueCount = n + 1;
        }
        if (g_player != 0) {
            self->data = g_player->data;
            self->charmLossObject = g_player->charmLossObject;
        }
    } else {
        if (r != 0x38F) {
            SetStateWalkerTarget(self->stateWalker, 0x384);
        }
        self->queueCount = 0;
        if ((ComputeCompletedGoals() & LEVEL_FLAG_VAULT) != 0) {
            FadeOutToGoalMovie(LEVEL_FLAG_VAULT);
        }
    }
}

// The combination lock: left and right pick a dial, up and down turn it (keys 0x385..0x38D, a dial
// and its turn; 0x38E opening, 0x38F open); when the three dials spell the combination, hundreds
// first, the vault opens (OpenVault) and the new move's label is shown. The queued sequences run
// one at a time.
void ControlVaultDials(Vault* self, PadRecord* pad, f32 dt)
{
    s32 cur;
    s32 target;

    GetStateWalkerCurrentKey(self->stateWalker, &cur);
    GetStateWalkerTargetKey(self->stateWalker, &target);
    s32 key = target == -1 ? cur : target;
    // Open: Sly is the active collider again. Opening with its lines done: settle open and select
    // the move just earned in the power-up menu.
    if (cur == 0x38F) {
        ActivateSwitchedCollider(g_player);
        return;
    }
    if (cur == 0x38E && target == cur) {
        if (self->queueCount == 0 && g_activeStepSequence == 0) {
            SetStateWalkerTarget(self->stateWalker, 0x38F);
            switch (self->reward) {
            case 2:
            case 0x10:
                SelectPowerUp(0);
                break;
            case 0x80:
                SelectPowerUp(4);
                break;
            case 8:
            case 0x1000:
                SelectPowerUp(2);
                break;
            case 4:
            case 0x400:
                SelectPowerUp(1);
                break;
            case 0x200:
                SelectPowerUp(5);
                break;
            case 0x8000:
                SelectPowerUp(6);
                break;
            case 0x40:
                SelectPowerUp(3);
                break;
            }
        }
    } else if (target != 0x38F) {
        if (target == 0x38E)
            return;
        // The d-pad, or the face buttons, pick the next or previous dial, or turn it up or down.
        s32 dir = -1;
        s32 h = GetPadHorizontalStep(pad);
        s32 v = GetPadVerticalStep(pad);
        if (h < 0)
            dir = 1;
        else if (h > 0)
            dir = 0;
        else if (v < 0)
            dir = 2;
        else if (v > 0)
            dir = 3;
        else if (pad->flags & 0x20)
            dir = 0;
        else if (pad->flags & 0x80)
            dir = 1;
        else if (pad->flags & 0x10)
            dir = 2;
        else if (pad->flags & 0x40)
            dir = 3;
        ClearPadPressedBits(pad, 0xF0);
        switch (dir) {
        case 0:
            if (key < 0x385)
                break;
            if (key < 0x388)
                SetStateWalkerTarget(self->stateWalker, 0x388);
            else if (key < 0x38B)
                SetStateWalkerTarget(self->stateWalker, 0x38B);
            break;
        case 1:
            if (key < 0x388)
                break;
            if (key < 0x38B)
                SetStateWalkerTarget(self->stateWalker, 0x385);
            else if (key < 0x38E)
                SetStateWalkerTarget(self->stateWalker, 0x388);
            break;
        case 2:
            switch (key) {
            case 0x385:
            case 0x386:
            case 0x387:
                SetStateWalkerTarget(self->stateWalker, 0x386);
                break;
            case 0x388:
            case 0x389:
            case 0x38A:
                SetStateWalkerTarget(self->stateWalker, 0x389);
                break;
            case 0x38B:
            case 0x38C:
            case 0x38D:
                SetStateWalkerTarget(self->stateWalker, 0x38C);
                break;
            }
            break;
        case 3:
            switch (key) {
            case 0x385:
            case 0x386:
            case 0x387:
                SetStateWalkerTarget(self->stateWalker, 0x387);
                break;
            case 0x388:
            case 0x389:
            case 0x38A:
                SetStateWalkerTarget(self->stateWalker, 0x38A);
                break;
            case 0x38B:
            case 0x38C:
            case 0x38D:
                SetStateWalkerTarget(self->stateWalker, 0x38D);
                break;
            }
            break;
        }
        // Each dial at rest on its digit of the combination, the first dial the hundreds.
        s32 i = 0;
        s32 code = self->combination;
        for (; i < 3; i++, code *= 10) {
            VaultDial* m = &self->dials[i];
            s32 t;
            s32 c;
            GetStateWalkerTargetKey(m->walker, &t);
            if (t != -1)
                break;
            GetStateWalkerCurrentKey(m->walker, &c);
            if (c - 0x390 != code / 100 % 10)
                break;
        }
        if (i >= 3 && (g_currentLevel->flags & 4) == 0) {
            OpenVault(self);
            return;
        }
    }
    // Run the queued lines one after another.
    if (self->queueCount > 0 && g_activeStepSequence == 0) {
        ChooseStepSequenceState((StepSequence*)self->queue[0]);
        self->queueCount--;
        CopyMemory(&self->queue[0], &self->queue[1], self->queueCount * 4);
    }
}

// After the base handler, message 12 from the trigger object either puts Sly at the vault (when seatsPlayer
// is set) or plays the next line of a reaction group chosen by the share of the level's clue bottles
// found: under half, under 80 percent, more, all but one (only before any blueprints), all, or the
// last vault still locked (IsLastVaultLocked).
void HandleVaultNotification(Vault* self, s32 msg, s32* rec)
{
    HandleSwitchedColliderNotification(self, msg, rec);
    if (msg == 12 && rec[1] == (s32)self->triggerObject) {
        if (self->seatsPlayer != 0 && g_player != 0) {
            g_player->targetSwitch = self;
            g_player->contextMode = PLAYER_CONTEXT_MODE_VAULT;
            SetPlayerState(g_player, PLAYER_STATE_CONTEXT, PLAYER_SUBSTATE_CONTEXT_IDLE);
        } else {
            s32 reaction;
            s32 found;
            s32 total;
            g_clueBottleCaption.vt->show(&g_clueBottleCaption);
            found = g_currentLevel->clueBottlesFound;
            total = g_currentWorld->clueBottleCount;
            reaction = VAULT_REACTION_NONE;
            if (found == total) {
                reaction = IsLastVaultLocked(self->reward) ? VAULT_REACTION_LAST_VAULT_LOCKED : VAULT_REACTION_ALL_FOUND;
            } else if ((g_saveData->vaultRewardBits & 0xF0000000) == 0) {
                // The progress lines play only until Sly has any episode's blueprints.
                if (found == total - 1) {
                    reaction = VAULT_REACTION_ONE_LEFT;
                } else {
                    f32 share = (f32)found / (f32)total;
                    if (share < 0.5f) {
                        reaction = VAULT_REACTION_UNDER_HALF;
                    } else if (share < 0.8f) {
                        reaction = VAULT_REACTION_UNDER_80_PERCENT;
                    } else {
                        reaction = VAULT_REACTION_MOST;
                    }
                }
            }
            if (reaction != VAULT_REACTION_NONE) {
                VaultReactionGroup* group = &self->reactionGroups[reaction];
                *(s32*)((StepSequence*)group->list[group->pick])->playedSlot = 0;
                ChooseStepSequenceState((StepSequence*)group->list[group->pick]);
                group->pick = (group->pick + 1) % group->n;
            }
        }
    }
}

// Adds a key to one of the vault's six reaction groups (at most 4 each).
void AddVaultReactionKey(Vault* list, u32 index, s32 key)
{
    VaultReactionGroup* record = &list->reactionGroups[index];
    u32 count = record->count;
    if (count < 4) {
        record->keys[count] = key;
        record->count = count + 1;
    }
}

// Opens the vault: the walker goes to 0x38E and the trigger is released. With a reward it records
// the level's vault opened (LEVEL_FLAG_VAULT) and counts it in the episode, adds the reward to
// GameProgress::vaultRewards, marks the first and second vault opened (optionFlags 8, 0x10),
// unlocks the every-vault reward when due, starts the opened sequence (0x37E for the Paris file,
// else 0x37F and a save) and queues the reward's own sequence.
void OpenVault(Vault* self)
{
    s32 sel;
    s32 idx;
    s32 n;
    s32 v;
    void* item;
    BaseObject* r;

    // The vault is open; the trigger is no longer heard and the queue is dropped.
    SetStateWalkerTarget(self->stateWalker, 0x38E);
    if (self->triggerObject == 0) {
        self->queueCount = 0;
    } else {
        ((BaseObject*)self->triggerObject)->desc->removeListener((BaseObject*)self->triggerObject, self);
        self->triggerObject = 0;
        self->queueCount = 0;
    }

    if (D_00270454 != 0) {
        PopStackElement(&g_elementStack);
    }
    // Record the reward, count the vault, and queue the lines for it.
    if ((self->reward & (s64)0xF000FFFF) != 0) {
        EpisodeRecord* ctx = g_currentEpisode;
        GameProgress* g = g_saveData;
        LevelRecord* ctl = g_currentLevel;

        ctx->vaultsOpened = ctx->vaultsOpened + 1;
        g->vaultRewards = g->vaultRewards | self->reward;
        self->world->vault = 0;
        ctl->flags = ctl->flags | 4;

        v = g->optionFlags;
        if ((v & 8) == 0) {
            g->optionFlags = v | 8;
        } else if ((v & 0x10) == 0) {
            g->optionFlags = v | 0x10;
        }

        if (ComputeCompletedGoals() & LEVEL_FLAG_VAULT) {
            UnlockGoalRewards(LEVEL_FLAG_VAULT);
        }

        sel = 0x37E;
        if (self->reward != 1) {
            sel = 0x37F;
            StartMemoryCardSave(&g_memoryCard);
        }

        r = (BaseObject*)FindFirstObjectById(self->world, 0x101, sel, self);
        if (r != 0) {
            r->desc->addToParent(r);
        }

        idx = self->rewardIndex;
        if (idx >= 0) {
            item = self->rewardSequences[idx];
            if (item != 0) {
                n = self->queueCount;
                self->queue[n] = item;
                self->queueCount = n + 1;
            }
        }
    }
}

// Initialises a rail, with no steering guide and no height limit.
void InitRail(Rail* self)
{
    InitObject(self);
    self->steerGuideId = -1;
    self->maxHeightAbove = 3.4028235e+38f;
}

// Registers the rail and appends it to the world's rails.
void RegisterRail(Rail* obj)
{
    RegisterObject(obj);
    AppendToList(&obj->world->rails, obj);
}

// Unregisters the rail and removes it from the world's rails.
void UnregisterRail(Rail* obj)
{
    UnregisterObject(obj);
    RemoveFromList(&obj->world->rails, obj);
}

// Starts the rail and looks up its steering guide by id, if it has one.
void StartRail(Rail* obj)
{
    StartObject(obj);
    if (obj->steerGuideId != -1)
        obj->steerGuide = (PathCurveObject*)FindFirstObjectById(obj->world, 4, obj->steerGuideId, obj);
}

// Copies the rail's data but keeps its own list link.
void CopyRail(Rail* self, Rail* src)
{
    PathCurveObjectLink link;

    link = self->link;
    CopyObjectData(self, src);
    self->link = link;
}

// Initialises the collider with idle times 0.5 to 1.0, the next sound time drawn at random around
// three seconds ahead, and f664 unset.
void InitObjectGatherer(ObjectGatherer* self)
{
    InitCollider(self);
    self->idleTimeMax = 1.0f;
    self->idleTimeMin = 0.5f;
    self->nextSoundTime = RandomGaussian(g_gameClock.time + 3.0f, 1.0f, 2.5f);
    self->coinDropCount = -1;
}

// Loads the collider, joins its member group, resolves its links, and gathers the objects with ids
// 0x269 to 0x287 that belong to it: those below 0x279 go to the low-detail list and the others to
// the high-detail list.
void LoadObjectGatherer(ObjectGatherer* self, BufferedStream* stream)
{
    s32 k = 0x269;
    LoadCollider(self, stream);
    FindOrBuildMemberGroup(&self->group, self);
    ResolveObjectLinks(self, 1, g_objectGathererLoadLinks);
    for (; k < 0x288; k++) {
        void* node = FindFirstObjectByIdMode1(self->world, k, self);
        if (node != 0) {
            ResolveAndStartObject((BaseObject*)node);
            if (k < 0x279) {
                self->lowObjects[self->lowCount++] = node;
            } else {
                self->highObjects[self->highCount++] = node;
            }
        }
    }
}

// Resolves its links and starts the placed object, then enters state 1 and remembers its position.
void StartObjectGatherer(ObjectGatherer* self)
{
    ResolveObjectLinks(self, 1, g_objectGathererStartLinks);
    StartPlacedObject(self);
    self->state = -1;
    SetObjectGathererState(self, 1);
    self->ringAdvancePos = self->worldPos;
}

// Registers the collider and appends it to the world list at 0x1C60.
void AddObjectGatherer(ObjectGatherer* obj)
{
    RegisterCollider(obj);
    AppendToList(&obj->world->objectGatherers, obj);
}

// Unregisters the collider and removes it from the world list at 0x1C60.
void RemoveObjectGatherer(ObjectGatherer* obj)
{
    UnregisterCollider(obj);
    RemoveFromList(&obj->world->objectGatherers, obj);
}

// Copies the collider but keeps this gatherer's own 64-bit value at 0x600.
void CopyObjectGatherer(ObjectGatherer* self, ObjectGatherer* src)
{
    PackedS64 kept;
    kept = self->q600;
    CopyCollider(self, src);
    self->q600 = kept;
}

struct GatherCandidate {
    u8 pad00[0x18];
    void* frame;            // 0x18
    u8 pad1C[0x40 - 0x1C];
    Vec4 pos;              // 0x40
};

// Physics step of the gatherer: after the collider step it turns toward its wander point (state 1)
// or its candidate's point (state 2) in the horizontal plane, and otherwise steers its rotation
// toward zero.
void StepObjectGatherer(ObjectGatherer* self, f32 dt)
{
    Vec4 delta;
    Mat3 basis;
    Vec4 target;
    StepCollider(self, dt);
    switch (self->state) {
    case 1:
        Vu0::Q(delta) = Vu0::Sub(Vu0::Q(self->wanderPoint), Vu0::Q(self->worldPos));
        delta.z = 0.0f;
        BuildBasisFromX(&delta, &basis);
        TurnColliderTowardRotation(self, dt, &basis, g_gathererTurnRamp);
        break;
    case 2:
        TransformPointBetweenFrames((PlacedObject*)((GatherCandidate*)self->candidate)->frame, 0, &((GatherCandidate*)self->candidate)->pos, &target);
        Vu0::Q(delta) = Vu0::Sub(Vu0::Q(target), Vu0::Q(self->worldPos));
        delta.z = 0.0f;
        BuildBasisFromX(&delta, &basis);
        TurnColliderTowardRotation(self, dt, &basis, g_gathererTurnRamp);
        break;
    default:
        SteerColliderTowardRotation(self, 0, 0, (Vec4*)&g_zeroVector, (f32*)self->rotationSpring, dt);
        break;
    }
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

// Slot 17 of the gatherer, each frame: its idle sound, its state's transitions (it and its
// neighbours flee to a hiding place once the active collider comes within 300), and its speed.
void UpdateObjectGatherer(ObjectGatherer* self, f32 dt)
{
    Vec4 dir;
    Vec4 target;
    SwitchedCollider* act = (SwitchedCollider*)GetActiveSwitchedCollider();
    UpdateCollider(self, dt);
    s32 state = self->state;
    // Where the active collider will be in half a second.
    if (act != 0) {
        u128 pos = Vu0::Q(act->worldPos);
        Vu0::Q(target) = Vu0::MulAddX(pos, Vu0::Q(act->velocity), Vu0::Scalar(0.5f));
    }
    if (state < 3) {
        if (state >= 0 && self->nextSoundTime < g_gameClock.time) {
            StartSoundEffect(0x3B, 0, self, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            self->nextSoundTime = RandomGaussian(g_gameClock.time + 3.0f, 1.0f, 2.5f);
        }
    }
    // The collider comes near an idle or wandering gatherer: it and those near it flee.
    if (act != 0 && (u32)state < 2 && Vu0::ToFloatMoved(Vu0::Dot(Vu0::Sub(Vu0::Q(target), Vu0::Q(self->worldPos)), Vu0::Sub(Vu0::Q(target), Vu0::Q(self->worldPos)))) < 90000.0f) {
        ListFrame frame;
        BeginListWalk::Of(&frame, &self->world->objectGatherers);
        ObjectGatherer* n;
        while ((n = NextInList<ObjectGatherer>::Of(&frame)) != 0) {
            if (self != n) {
                s32 near = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Sub(Vu0::Q(n->worldPos), Vu0::Q(self->worldPos)), Vu0::Sub(Vu0::Q(n->worldPos), Vu0::Q(self->worldPos)))) < self->neighborRadius * self->neighborRadius;
                if (near) {
                    SetObjectGathererState(n, 2);
                }
            }
        }
        state = 2;
        g_activeListFrames = frame.prev;
    } else {
        s32 side;
        s32 go;
        switch (state) {
        // Idle: wander once the time is up.
        case 0:
            if (self->modeEndTime < g_gameClock.time) {
                state = 1;
            }
            break;
        // Wandering: hop forward when stuck on the ground; rest when the time is up or the point is
        // reached.
        case 1: {
            go = 0;
            if (self->ring == 0 && self->modeStartTime + 0.5f < g_gameClock.time && Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->velocity))) < self->state1Speed * 0.1f) {
                go = FindColliderFloorContact(self, 0, &side) != 0;
            }
            if (go) {
                Vec4 push;
                Vu0::Q(push) = Vu0::MulXSum(Vu0::Q(self->worldRot.r[0]), Vu0::Scalar(self->state1Speed * 0.7f), Vu0::Q(g_unitZVector), Vu0::ScalarAt(self->upwardPush));
                self->desc02()->setVelocity(self, &push);
                break;
            }
            if (self->modeEndTime < g_gameClock.time) {
                state = 0;
                break;
            }
            if (Vu0::ToFloatMoved(Vu0::DotXY(Vu0::Sub(Vu0::Q(self->wanderPoint), Vu0::Q(self->worldPos)), Vu0::Sub(Vu0::Q(self->wanderPoint), Vu0::Q(self->worldPos)))) < 400.0f) {
                state = 0;
            }
            break;
        }
        // Fleeing: hop when stuck; wander again when the time is up; hide once inside the place.
        case 2: {
            go = 0;
            if (self->ring == 0 && self->modeStartTime + 0.7f < g_gameClock.time && Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->velocity))) < self->state2Speed * 0.3f) {
                go = FindColliderFloorContact(self, 0, &side) != 0;
            }
            if (go) {
                Vec4 push;
                Vu0::Q(push) = Vu0::MulXSum(Vu0::Q(self->worldRot.r[0]), Vu0::Scalar(self->state2Speed * 0.5f), Vu0::Q(g_unitZVector), Vu0::ScalarAt(self->upwardPush));
                self->desc02()->setVelocity(self, &push);
                break;
            }
            if (self->modeEndTime < g_gameClock.time) {
                state = 1;
                break;
            }
            if (self->candidate != 0 && TestPointAgainstObjectShape((ObjectGatherer*)self->candidate, &self->worldPos) != 0) {
                state = 4;
            }
            break;
        }
        case 3:
            break;
        // Hidden: come out and wander after the time once the collider is over 600 away (the walk
        // tests this gatherer's own distance, under 300, which fails there); else stay still.
        case 4:
            if (self->modeEndTime < g_gameClock.time && act != 0 && 360000.0f < Vu0::ToFloatMoved(Vu0::Dot(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(act->worldPos)), Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(act->worldPos))))) {
                ListFrame frame;
                s32 any = 0;
                BeginListWalk::Of(&frame, &self->world->objectGatherers);
                while (NextInList<ObjectGatherer>::Of(&frame) != 0) {
                    if (Vu0::ToFloatMoved(Vu0::Dot(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(act->worldPos)), Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(act->worldPos)))) < 90000.0f) {
                        any = 1;
                        break;
                    }
                }
                if (any != 0) {
                    self->modeEndTime = g_gameClock.time + RandomFloatInRange(0.2f, 3.0f);
                } else {
                    state = 1;
                }
                g_activeListFrames = frame.prev;
            } else {
                self->desc02()->setVelocity(self, (Vec4*)&g_zeroVector);
                self->desc02()->setSpin(self, (Vec4*)&g_zeroVector);
            }
            break;
        }
    }
    SetObjectGathererState(self, state);
    // Wandering and fleeing run toward their point, slower near the hiding place and while still
    // turned away from it.
    switch (state) {
    case 1:
    case 2: {
        f32 speed;
        if (state == 1) {
            Vu0::Q(self->heading) = Vu0::Sub(Vu0::Q(self->wanderPoint), Vu0::Q(self->worldPos));
            speed = self->state1Speed;
        } else {
            speed = self->state2Speed;
            Vec4 at;
            TransformPointBetweenFrames((PlacedObject*)(((GatherCandidate*)self->candidate)->frame), 0, &((GatherCandidate*)self->candidate)->pos, &at);
            u128 d = Vu0::Sub(Vu0::Q(at), Vu0::Q(self->worldPos));
            f32 dist = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(d, d)));
            if (dist < 500.0f) {
                speed = self->state2Speed <? (g_gathererApproachCurve[0] + dist * (g_gathererApproachCurve[1] + dist * g_gathererApproachCurve[2]));
            }
            Vu0::Q(self->heading) = d;
        }
        dir = self->heading;
        Vu0::Q(dir) = Vu0::DivX(Vu0::Q(dir), Vu0::Length(Vu0::Q(dir)));
        f32 c = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(self->worldRot.r[0]), Vu0::Q(dir)));
        f32 lo = 0.0f;
        f32 hi = 1.0f;
        if (c < lo) {
            c = lo;
        } else if (hi < c) {
            c = hi;
        }
        self->currentSpeed = c * speed;
        ClearRootTries(self);
        return;
    }
    case 0:
    case 3:
    case 4:
        self->currentSpeed = 0.0f;
        return;
    }
}

ASM_FUNC(func_0019BB10);

ASM_FUNC(func_0019BB90);

// Draws the gatherer with the object that matches its state: the base object in state 0, one of the
// low-detail ring in state 1 and one of the high-detail ring in state 2 (the ring index advancing
// each time it has moved farther than a threshold since the last change); nothing while suspended
// (state 4) or when flag bit 32 is set.
void ApplyObjectGathererLodObject(ObjectGatherer* self, void* cam, void* xf)
{
    Vec4 transform[4];
    ListFrame frame;
    PlacedObject* obj;
    if (self->state == 4) {
        return;
    }
    if (self->flags & 0x100000000ULL) {
        return;
    }
    BuildPlacedObjectTransform(self, (Quad16*)xf, (ScaledTransform*)transform);
    switch (self->state) {
    case 0:
        obj = (PlacedObject*)self->lodObject;
        obj->desc02()->applyTransform(obj, cam, transform);
        break;
    case 1: {
        f32 r = self->ringStepInStateOne * self->ringStepInStateOne;
        u128 d = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(self->ringAdvancePos));
        s32 far = r < Vu0::ToFloatMoved(Vu0::Dot(d, d));
        if (far) {
            self->ring = (self->ring + 1) % self->lowCount;
            Vu0::Q(self->ringAdvancePos) = Vu0::Q(self->worldPos);
        }
        obj = (PlacedObject*)self->lowObjects[self->ring];
        obj->desc02()->applyTransform(obj, cam, transform);
        break;
    }
    case 2: {
        f32 r = self->ringStepInStateTwo * self->ringStepInStateTwo;
        u128 d = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(self->ringAdvancePos));
        s32 far = r < Vu0::ToFloatMoved(Vu0::Dot(d, d));
        if (far) {
            self->ring = (self->ring + 1) % self->highCount;
            Vu0::Q(self->ringAdvancePos) = Vu0::Q(self->worldPos);
        }
        obj = (PlacedObject*)self->highObjects[self->ring];
        obj->desc02()->applyTransform(obj, cam, transform);
        break;
    }
    default:
        return;
    }
}

// The first time (state not yet 3), sets state 3 and sends kind 6, with the event's position and
// velocity, to its group; always returns 1.
s32 HandleObjectGathererObjectEvent(ObjectGatherer* self, ObjectEvent* ev)
{
    SlotMessage loc;
    if (self->state != 3) {
        SetObjectGathererState(self, 3);
        BaseObject* obj = (BaseObject*)self->group;
        if (obj != 0) {
            loc.kind = 6;
            loc.vb = ev->pos;
            loc.va = ev->velocity;
            obj->desc->receiveMessage(obj, &loc);
        }
    }
    return 1;
}

// Picks, of the class 0x7C objects within reach, the one farthest from the active collider along
// the segment to it, and keeps it in f660.
void ChooseObjectGathererCandidate(ObjectGatherer* self)
{
    ListFrame frame;
    Vec4 point;
    f32 t;
    f32 dist;
    f32 bestDist;
    f32 bestT;
    f32 bestLen;
    GatherCandidate* best;
    if (GetActiveSwitchedCollider() == 0) {
        return;
    }
    best = 0;
    bestDist = 0.0f;
    BeginListWalk::Of(&frame, &self->world->gatherTargets);
    GatherCandidate* node;
    while ((node = NextInList<GatherCandidate>::Of(&frame)) != 0) {
        TransformPointBetweenFrames((PlacedObject*)node->frame, 0, &node->pos, &point);
        f32 reach = self->neighborRadius;
        f32 reach2 = reach * reach;
        u128 off = Vu0::Sub(Vu0::Q(point), Vu0::Q(self->worldPos));
        s32 far = reach2 < Vu0::ToFloatMoved(Vu0::Dot(off, off));
        if (!far) {
            MeasurePointToSegment(&((PlacedObject*)GetActiveSwitchedCollider())->worldPos, &self->worldPos, &point, &t, &dist);
            f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(point), Vu0::Q(self->worldPos))));
            if (bestDist < dist || (t < 0.0001f && bestT < 0.0001f && len < bestLen)) {
                bestT = t;
                bestDist = dist;
                best = node;
                bestLen = len;
            }
        }
    }
    self->candidate = best;
    g_activeListFrames = frame.prev;
}

// Suspends the gatherer (suspend non-zero: it leaves the world's list at +0x1C60 and its object is
// turned off) or resumes it (it rejoins the list, its object is turned on and it is placed clear of
// contacts at the candidate's point). Sets the listed state of its collider and all its parts to
// match and zeroes its velocities.
void SetObjectGathererSuspended(ObjectGatherer *self, s32 suspend)
{
    if (suspend != 0) {
        RemoveFromList(&self->world->objectGatherers, self);
        ((BaseObject *)self->companionObject)->desc->removeFromParent((BaseObject *)self->companionObject);
    } else {
        Quad4 buf;
        AppendToList(&self->world->objectGatherers, self);
        ((BaseObject *)self->companionObject)->desc->addToParent((BaseObject *)self->companionObject);
        TransformPointBetweenFrames((PlacedObject*)((GatherCandidate*)self->candidate)->frame, 0,
                      &((GatherCandidate*)self->candidate)->pos, (Vec4*)&buf);
        PlaceColliderClearOfContacts((Collider*)self, (Vec4*)&buf, (Vec4*)&g_unitZVector);
    }
    SetColliderPartListed(self, suspend == 0);
    ListWalker it(&self->parts);
    s32 node = it.Next();
    while (node != 0) {
        SetColliderPartListed((ObjectGatherer *)node, suspend == 0);
        node = it.Next();
    }
    self->desc02()->setVelocity(self, (Vec4 *)&g_zeroVector);
    self->desc02()->setSpin(self, (Vec4 *)&g_zeroVector);
}

// Switches the gatherer to a new mode (nothing if unchanged): leaving 4 un-suspends it; mode 0 is
// idle (a random time between idleTimeMin and idleTimeMax), 1 is wandering to a random point within
// wanderRadius for 3 to 5 s, 2 goes to a chosen candidate for up to 10 s, 3 plays sound 0x3A and
// drops its coins at its position (DropRewardPickups), and 4 suspends it for 3 to 15 s.
void SetObjectGathererState(ObjectGatherer* self, s32 mode)
{
    Vec4 offset;
    if (self->state == mode) {
        return;
    }
    if (self->state == 4) {
        SetObjectGathererSuspended(self, 0);
        self->candidate = 0;
    }
    ((PlacedObject*)self->companionObject)->visibilityMask = 14;
    self->modeEndTime = g_gameClock.time;
    switch (mode) {
    case 0:
        self->modeEndTime = self->modeEndTime + RandomFloatInRange(self->idleTimeMin, self->idleTimeMax);
        self->ring = 0;
        Vu0::Q(self->ringAdvancePos) = Vu0::Q(self->worldPos);
        break;
    case 1: {
        f32 angle = RandomFloatInRange(0.0f, 6.2831855f);
        f32 radius = RandomFloatInRange(0.0f, self->wanderRadius);
        ComputePolarOffset((Vec3*)&offset, angle, radius, 0.0f);
        Vu0::Q(self->wanderPoint) = Vu0::Add(Vu0::Q(self->initialPos), Vu0::Q(offset));
        self->ring = 0;
        self->modeEndTime = self->modeEndTime + RandomFloatInRange(3.0f, 5.0f);
        break;
    }
    case 2:
        ChooseObjectGathererCandidate(self);
        self->modeEndTime = self->modeEndTime + 10.0f;
        self->ring = 0;
        break;
    case 3:
        StartSoundEffect(0x3A, 0, 0, &self->worldPos, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        DropRewardPickups(&g_assistController, &self->worldPos, self->coinDropCount, self->coinDropKeepsCountdowns);
        self->desc->removeFromParent(self);
        break;
    case 4:
        SetObjectGathererSuspended(self, 1);
        self->modeEndTime = self->modeEndTime + RandomFloatInRange(3.0f, 15.0f);
        break;
    }
    self->state = mode;
    self->modeStartTime = g_gameClock.time;
}

// Registers the object and appends it to the world list at 0x1C6C.
void RegisterGatherTarget(BaseObject* obj)
{
    RegisterObject(obj);
    AppendToList(&obj->world->gatherTargets, obj);
}

// Unregisters the object and removes it from the world list at 0x1C6C.
void UnregisterGatherTarget(BaseObject* obj)
{
    UnregisterObject(obj);
    RemoveFromList(&obj->world->gatherTargets, obj);
}

// Initialises the object with both ids at 0x34 and 0x38 unset (-1).
void InitAimBlendGrid(AimBlendGrid* obj)
{
    InitObject(obj);
    obj->sampledObjectId = -1;
    obj->rootObjectId = -1;
}

// Slot 10 of the aim blend grid (class 0x8B).
// Loads an aim blend grid from the stream: 24 slot ids, the resolution, the mesh, the per-point
// records (computing each one's 24 blend weights from its grid coordinates), the cells (16 bytes
// each), and the plane tree of nodes and leaves with its child links (positive numbers a node,
// negative a cell), then a float and the property records.
void LoadAimBlendGrid(AimBlendGrid* o, LoadStream* in)
{
    {
        s32 i = 0x17;
        s32* p = &o->slots[0].id;
        do {
            i--;
            *p = ReadBufferedS16((BufferedStream*)in);
            p += 8;
        } while (i >= 0);
    }
    // The mesh, and each point's blend weights from its place in the grid.
    s32 i = 0;
    o->resolution = ReadBufferedS16((BufferedStream*)in);
    ReadMeshFromStream((BufferedStream*)in, &o->mesh);
    o->pointRecords = (GridRecord*)AllocateZeroedFrontMemory(o->mesh.vertCount * 100);
    for (i = 0; i < o->mesh.vertCount; i++) {
        f32 x;
        f32 y;
        f32 z;
        GridRecord* r = &o->pointRecords[i];
        o->pointRecords[i].id = ReadBufferedS8((BufferedStream*)in);
        DecodeAimBlendGridIndex(o, i, &x, &y, &z);
        ComputeGridBlendWeights(o, (f32*)r->pos, x, y, z);
    }
    // The cells: four corner indices each.
    o->cellCount = ReadBufferedS16((BufferedStream*)in);
    o->cells = (u8*)AllocateZeroedFrontMemory(o->cellCount << 4);
    for (s32 e = 0; e < o->cellCount; e++) {
        s32* r = (s32*)(o->cells + (e << 4));
        s32 j = 3;
        do {
            j--;
            *r = ReadBufferedS16((BufferedStream*)in);
            r++;
        } while (j >= 0);
    }
    // The plane tree: each node's plane face and its two children.
    o->nodeCount = o->fD4 = ReadBufferedS16((BufferedStream*)in);
    o->nodes = (AimPlaneNode*)AllocateZeroedFrontMemory(o->nodeCount * 12);
    o->leaves = (AimPlaneEdge*)AllocateZeroedFrontMemory(o->nodeCount << 3);
    for (s32 n = 0; n < o->nodeCount; n++) {
        AimPlaneNode* t = &o->nodes[n];
        AimPlaneEdge* e = &o->leaves[n];
        s32 a = ReadBufferedS16((BufferedStream*)in);
        s32 b = ReadBufferedS16((BufferedStream*)in);
        s32 c = ReadBufferedS16((BufferedStream*)in);
        t->a = (u8*)o->mesh.faces + (a << 5);
        if (b > 0) {
            b--;
            t->b = (u8*)&o->nodes[b];
        } else if (b < 0) {
            b = ~b;
            e->a = o->cells + (b << 4);
        }
        if (c > 0) {
            c--;
            t->c = (u8*)&o->nodes[c];
        } else if (c < 0) {
            c = ~c;
            e->b = o->cells + (c << 4);
        }
    }
    o->fE0 = ReadBufferedFloat((BufferedStream*)in);
    ReadPropertyRecords(o, in);
}

// Slot 16 of the aim blend grid.
// Starts the grid: finds its root and sampled objects and the 24 slot objects, builds the combined
// blend animation from them and samples it at the grid's blend point (and at a second point if
// there is a second vector, otherwise both are the same), keeping the sample time and the two
// resulting points.
void StartAimBlendGrid(AimBlendGrid* self)
{
    GridBlendSlot* s;
    s32 i;
    StartObject(self);
    self->rootObject = FindFirstObjectByIdMode4(self->world, self->rootObjectId, self);
    if (self->rootObject == 0) return;
    self->sampledObject = FindFirstObjectByIdMode1(self->world, self->sampledObjectId, self->rootObject);
    if (self->sampledObject == 0) return;
    // Combine the 24 slot animations into one blend.
    for (i = 0; i < 24; i++) {
        s = &self->slots[i];
        SlotObject* n = (SlotObject*)FindFirstObjectByIdMode1(self->world, s->id, self->rootObject);
        s->object = n;
        if (n != 0) n->vtbl[7](n);
    }
    ComputeWrappedDeltas(0x20, 0x18, (u8*)self->slots, 0x10, 2, D_0026ABD0);
    BuildCombinedBlendAnimation((Collider*)self->rootObject, 0x20, 0x18, (u8*)self->slots, 1, D_0026ABE0, D_0026ABD8, (BlendAnimation**)&self->blendAnimation);
    if (self->blendAnimation->key == 0) self->blendAnimation->key = 1;
    void* nd = FindFirstObjectByIdMode1(self->world, 0x36, self->rootObject);
    if (nd != 0) SetBlendEntryRecordFlag(self->blendAnimation, nd);
    // Sample the blend at the grid's own point, and at its second point when it has one.
    f32 buf[24];
    ComputeGridBlendWeights(self, buf, self->blendX, self->blendY, self->blendZ);
    GridBlendSlot* d = self->slots;
    f32* src = buf;
    for (i = 0; i < 24; i++, d++) *(f32*)d = *src++;
    SetBlendItemWeights(self->blendAnimation, 0x20, 0x18, self->slots);
    SampleAnimationFrameChain(self->blendAnimation, self->blendAnimation->sequences->p8->f8, 0.0f, (PlacedObject*)self->sampledObject, (PlacedObject*)self->rootObject, 1,
                  (Vec4*)&self->blendPoint, 0, 0, 0);
    self->sampleTime = self->blendAnimation->sequences->p8->f8;
    if (self->hasSecondVector != 0) {
        ComputeGridBlendWeights(self, buf, self->secondBlendX, self->secondBlendY, self->secondBlendZ);
        d = self->slots;
        src = buf;
        for (i = 0; i < 24; i++, d++) *(f32*)d = *src++;
        SetBlendItemWeights(self->blendAnimation, 0x20, 0x18, self->slots);
        SampleAnimationFrameChain(self->blendAnimation, self->blendAnimation->sequences->p8->f8, 0.0f, (PlacedObject*)self->sampledObject, (PlacedObject*)self->rootObject, 1,
                      (Vec4*)&self->originPoint, 0, 0, 0);
    } else {
        self->originPoint = self->blendPoint;
    }
    self->f50 = 1;
}

// Weights of the four corners of a cell for the point, from the planes of its faces (the sides'
// cross products), then blends the corners' 24 floats by those weights into self's slots and
// gives them to the renderer.
void BlendCellCornerRecords(AimBlendGrid* self, GridCell* cell, Quad16* point)
{
    s32 tri[3];
    Vec4 side1;
    Vec4 side2;
    Vec4 normal;
    f32 weight[4];
    s32 i;
    s32 j;
    s32 k;
    // Each corner's weight: how far the point is from the face opposite it, as a share of the
    // corner's own distance.
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 3; j++) {
            tri[j] = cell->corner[(i + j + 1) % 4];
        }
        Vec4* points = (Vec4*)self->mesh.verts;
        Vu0::Q(side1) = Vu0::Sub(Vu0::Q(points[tri[1]]), Vu0::Q(points[tri[0]]));
        Vu0::Q(side2) = Vu0::Sub(Vu0::Q(points[tri[2]]), Vu0::Q(points[tri[0]]));
        Vu0::Q(normal) = Vu0::Cross(Vu0::Q(side1), Vu0::Q(side2));
        Vu0::Q(normal) = Vu0::DivX(Vu0::Q(normal), Vu0::Length(Vu0::Q(normal)));
        f32 along = Vu0::ToFloat(Vu0::Dot(Vu0::Q(*point), Vu0::Q(normal)));
        f32 corner0 = Vu0::ToFloat(Vu0::Dot(Vu0::Q(points[tri[0]]), Vu0::Q(normal)));
        f32 cornerI = Vu0::ToFloat(Vu0::Dot(Vu0::Q(points[cell->corner[i]]), Vu0::Q(normal)));
        weight[i] = (along - corner0) / (cornerI - corner0);
    }
    // Sum the corners' records by those weights.
    for (k = 23; k >= 0; k--) {
        f32* out = (f32*)self->slots;
        out[k * 8] = 0.0f;
    }
    for (i = 0; i < 4; i++) {
        f32 w = weight[i];
        f32* record = (f32*)self->pointRecords[cell->corner[i]].pos;
        for (k = 0; k < 24; k++) {
            f32* out = (f32*)self->slots;
            out[k * 8] += record[k] * w;
        }
    }
    SetBlendItemWeights(self->blendAnimation, 0x20, 0x18, self->slots);
}

// Computes the 24 blend weights for a grid coordinate (x in -1 to 1, y in 0 to 1, z in 0 to 3):
// products of the weights along each axis (two on x on each side of zero, two on y, and linear
// weights between the four z levels), written in the order of the slots.
void ComputeGridBlendWeights(AimBlendGrid* self, f32* out, f32 x, f32 y, f32 z)
{
    f32 xa, xb;
    f32 z1, z2, z3;
    f32 ny = 1.0f - y;
    if (x < 0.0f) {
        xb = x + 1.0f;
        xa = -x;
        x = 0.0f;
    } else {
        xb = 1.0f - x;
        xa = 0.0f;
    }
    if (z < 1.0f) {
        z3 = 1.0f - z;
        z2 = 0.0f;
        z1 = 0.0f;
    } else if (z < 2.0f) {
        z = 2.0f - z;
        z2 = 0.0f;
        z1 = 1.0f - z;
        z3 = 0.0f;
    } else {
        z1 = 3.0f - z;
        z = 0.0f;
        z2 = 1.0f - z1;
        z3 = 0.0f;
    }
    // The 24 weights in retail's order: every xa and xb product but out[7] and out[15] first,
    // then the x products with out[7] and out[15] among them. sched1 orders these products by
    // register weight, then by source order (docs/toolchain/sched1.md, "Thirty-two products of
    // equal priority"), and only this order gives retail's registers.
    out[0] = z3 * ny * xa;
    out[4] = z3 * y * xa;
    out[8] = z3 * ny * xb;
    out[1] = z * ny * xa;
    out[5] = z * y * xa;
    out[12] = z3 * y * xb;
    out[9] = z * ny * xb;
    out[13] = z * y * xb;
    out[2] = z1 * ny * xa;
    out[6] = z1 * y * xa;
    out[3] = z2 * ny * xa;
    out[10] = z1 * ny * xb;
    out[14] = z1 * y * xb;
    out[11] = z2 * ny * xb;
    out[16] = z3 * ny * x;
    out[20] = z3 * y * x;
    out[17] = z * ny * x;
    out[21] = z * y * x;
    out[7] = z2 * y * xa;
    out[15] = z2 * y * xb;
    out[18] = z1 * ny * x;
    out[22] = z1 * y * x;
    out[19] = z2 * ny * x;
    out[23] = z2 * y * x;
}

// Turns a grid cell index back into three coordinates: the index is split by (n+1)*(3n+1) and by
// 3n+1, and each part divided by the resolution n (the first one after subtracting n).
void DecodeAimBlendGridIndex(AimBlendGrid* self, s32 p, f32* out0, f32* out1, f32* out2)
{
    s32 n = self->resolution;
    s32 q = p / ((n + 1) * (3 * n + 1));
    s32 r = p - q * (n + 1) * (3 * n + 1);
    s32 m = r / (3 * n + 1);
    s32 s = r - m * (3 * n + 1);
    *out0 = (f32)(q - n) / (f32)self->resolution;
    *out1 = (f32)m / (f32)self->resolution;
    *out2 = (f32)s / (f32)self->resolution;
}

// Stores the blend vector.
void SetAimBlendGridVector(AimBlendGrid* value, f32 x, f32 y, f32 z)
{
    value->blendX = x;
    value->blendY = y;
    value->blendZ = z;
}

// Stores the blend vector and marks that the second vector is set.
void SetAimBlendGridVectorFlagged(AimBlendGrid* self, f32 x, f32 y, f32 z)
{
    self->hasSecondVector = 1;
    self->blendX = x;
    self->blendY = y;
    self->blendZ = z;
}

// What PlaceFramePointAtTime reads: an object to place at a time (+0x18) and a point in its frame (+0x40).
struct FramePoint {
    u8 pad0[0x18];
    void* object;           // 0x18
    u8 pad1C[0x40 - 0x1C];
    Vec4 point;            // 0x40
};

// Gives where a point fixed to an object's frame is at time t: the object's position and rotation
// at t applied to the point.
void PlaceFramePointAtTime(void* self, FramePoint* p, Vec4* out, f32 t)
{
    Vec4 pos;
    Mat3 rot;
    ComputeObjectFrameAtTime((PlacedObject*)p->object, 0, t, &pos, &rot, 0, 0);
    Vu0::Q(*out) = Vu0::Add(Vu0::Rotate(rot, Vu0::Q(p->point)), Vu0::Q(pos));
}

// What PlaceFramePointInOwnerFrame reads of its first argument: the object whose frame it measures in.
struct FrameOwnerView {
    u8 pad0[0x3C];
    void* object;           // 0x3C
};

// The point PlaceFramePointAtTime places at time t, in the frame of self's object at that time.
void PlaceFramePointInOwnerFrame(void* self, void* p, void* out, f32 t)
{
    Vec4 pos;
    Vec4 point;
    Mat3 rot;
    PlaceFramePointAtTime(self, (FramePoint*)p, &point, t);
    ComputeObjectFrameAtTime((PlacedObject*)(((FrameOwnerView*)self)->object), 0, t, &pos, &rot, 0, 0);
    Vu0::Q(point) = Vu0::Sub(Vu0::Q(point), Vu0::Q(pos));
    Vu0::Q(*(Vec4*)out) = Vu0::RotateTransposed(rot, Vu0::Q(point));
}

struct TreePlane {
    Vec4 normal;
    f32 dist;
};

// Walks the plane tree from node (the root if null) to the leaf cell that holds pt: it goes to the
// child on the side of the node's plane that the point is on (distance within 0.0001 counts as on
// the plane and tries the far child first, then the near one) and gives the cell found.
u8* FindPlaneTreeLeafAtPoint(AimBlendGrid* self, AimPlaneNode* node, Vec4* pt)
{
    if (node == 0) {
        node = self->nodes;
    }
    for (;;) {
        TreePlane* plane = (TreePlane*)node->a;
        f32 d = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(*pt), Vu0::Q(plane->normal))) - plane->dist;
        if (d < -0.0001f) {
            if (node->b == 0) {
                return self->leaves[node - self->nodes].a;
            }
            node = (AimPlaneNode*)node->b;
        } else if (d > 0.0001f) {
            if (node->c == 0) {
                return self->leaves[node - self->nodes].b;
            }
            node = (AimPlaneNode*)node->c;
        } else {
            // On the plane: the far side first, then the near side.
            u8* r;
            if (node->c == 0) {
                r = self->leaves[node - self->nodes].b;
            } else {
                r = FindPlaneTreeLeafAtPoint(self, (AimPlaneNode*)node->c, pt);
            }
            if (r != 0) {
                return r;
            }
            if (node->b == 0) {
                return self->leaves[node - self->nodes].a;
            }
            node = (AimPlaneNode*)node->b;
        }
    }
}

// Bisects the segment from self's point at 0x90 to *from for the last place FindPlaneTreeLeafAtPoint accepts
// (ten halvings); the point, what it returned there and the distance from *from, into the
// outputs that are not 0.
void FindNearestAcceptedPointOnSegment(void* a, void* b, void* c, void* d, void* e)
{
    u8* self = (u8*)a;
    Vec4* from = (Vec4*)b;
    Vec4* out = (Vec4*)c;
    s32* hit = (s32*)d;
    f32* dist = (f32*)e;
    Vec4 point;
    Vec4 best;
    // A point already inside the grid is its own answer.
    s32 first = (s32)FindPlaneTreeLeafAtPoint((AimBlendGrid*)self, 0, from);
    s32 found;
    if (first != 0) {
        if (out != 0) {
            *out = *from;
        }
        if (hit != 0) {
            *hit = first;
        }
        if (dist != 0) {
            *dist = 0.0f;
        }
        return;
    }
    // Otherwise halve the segment ten times toward the inside.
    found = 0;
    f32 lo = 0.0f;
    f32 hi = 1.0f;
    for (s32 i = 9; i >= 0; i--) {
        f32 t = (lo + hi) * 0.5f;
        Vu0::Q(point) = Vu0::MulXSum(Vu0::Q(*(Vec4*)&((AimBlendGrid*)self)->originPoint), Vu0::Scalar(1.0f - t), Vu0::Q(*from), Vu0::Scalar(t));
        s32 r = (s32)FindPlaneTreeLeafAtPoint((AimBlendGrid*)self, 0, &point);
        if (r != 0) {
            found = r;
            lo = t;
            best = point;
        } else {
            hi = t;
        }
    }
    if (found == 0) {
        best = *(Vec4*)&((AimBlendGrid*)self)->blendPoint;
        found = (s32)FindPlaneTreeLeafAtPoint((AimBlendGrid*)self, 0, &best);
    }
    if (out != 0) {
        *out = best;
    }
    if (hit != 0) {
        *hit = found;
    }
    if (dist != 0) {
        Vu0::StoreX(*dist, Vu0::Length(Vu0::Sub(Vu0::Q(*from), Vu0::Q(best))));
    }
}

// Given a target, takes the remaining aim time (at least the clock minimum), finds the target's
// point in the frame, the nearest accepted point on the grid, and blends the corner records there.
void TrackAimTargetObject(Player* self, AimBlendGrid* x, void* y)
{
    Quad16 q0;
    Quad16 q1;
    GridCell* w20;
    s32 w24;
    if (y != 0) {
        f32 d = self->caneModeEndTime - g_gameClock.time;
        if (d < g_gameClock.dt) {
            d = g_gameClock.dt;
        }
        PlaceFramePointInOwnerFrame(x, y, &q0, d);
        FindNearestAcceptedPointOnSegment(x, &q0, &q1, &w20, &w24);
        BlendCellCornerRecords(x, w20, &q1);
    }
}

// Takes the player's position into the path curve object's frame, asks the curve (method 12) for
// the point it follows from the time in k, converts that point into the player's frame, finds the
// nearest accepted point on the grid's cells and blends the cell's corner records toward it.
void TrackAimTargetPoint(Player* self, AimBlendGrid* dst, PathCurveObject* src, f32* k)
{
    Vec4 local;
    Vec4 onCurve;
    Quad16 q2;
    Quad16 q3;
    GridCell* w40;
    s32 w44;
    TransformPointBetweenFrames(0, (PlacedObject*)src->parent, &self->worldPos, &local);
    PathCurve* o = src->curve;
    if (o->vt->findNearestNearLength != 0) {
        o->vt->findNearestNearLength(o, *k, &local, 0, &onCurve, 0, 0, k);
    }
    TransformPointBetweenFrames((PlacedObject*)src->parent, (PlacedObject*)self, &onCurve, (Vec4*)&q2);
    FindNearestAcceptedPointOnSegment(dst, &q2, &q3, &w40, &w44);
    BlendCellCornerRecords(dst, w40, &q3);
}
