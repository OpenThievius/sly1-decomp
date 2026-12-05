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
#include "power_up.h"

// A descriptor slot called by its index (the slots past class 0x01's, whose types the
// descriptors give differently).
typedef s32 (*SlotTest)(void* self);
typedef void (*SlotFn)(void* self);
typedef void (*SlotFnInt)(void* self, s32 a);

// The object set's own descriptor slots: its activation state (GetObjectSetActivationState: 0 not
// attached, 1 active, 2 inactive), its collect (CollectObjectSet) and the notice to its member
// group (NotifyObjectSetTarget).
enum ObjectSetSlot {
    OBJECT_SET_SLOT_ACTIVATION_STATE = 76,
    OBJECT_SET_SLOT_COLLECT = 77,
    OBJECT_SET_SLOT_NOTIFY_TARGET = 78,
};
enum ObjectSetActivationState {
    OBJECT_SET_DETACHED = 0,
    OBJECT_SET_ACTIVE = 1,
    OBJECT_SET_INACTIVE = 2,
};

// The classes this file's families test for (config/us/classes.tsv) [inference: names by use].
enum ObjectGathererFileClass {
    OBJECT_SET_CONTACT_CLASS_A = 0x08,      // an object set may touch these two classes only
    OBJECT_SET_CONTACT_CLASS_B = 0x3B,
    CLUE_BOTTLE_HOLDER_CLASS = 0x20,        // what a clue bottle may sit in (turned off with it)
    CLUE_BOTTLE_CLASS = 0x2E,
    STATE_WALKER_OBJECT_CLASS = 0x5C,
};

// The class flag that marks a child an object set gathers when it loads.
#define OBJECT_SET_MEMBER_FLAG 0x40

// A clue bottle's keyframe objects (its bob), ids 0x318 up to 0x337, and its script event on
// collection.
#define CLUE_BOTTLE_KEYFRAME_FIRST 0x318
#define CLUE_BOTTLE_KEYFRAME_END 0x338
#define OBJECT_SET_EVENT_COLLECTED 2

// The state walker group's keys: every walker starts at one of the two, by the episode flag.
#define STATE_WALKER_GROUP_KEY_UNSET 0x22E
#define STATE_WALKER_GROUP_KEY_SET 0x22F
#define STATE_WALKER_GROUP_MAX 8

// GameProgress::optionFlags bits for scenes played once [inference: Bentley's lines].
enum OnceSceneFlag {
    ONCE_SCENE_FIRST_BOTTLE = 0x1,      // sequence 0x348
    ONCE_SCENE_LAST_BOTTLE = 0x4,       // sequence 0x34A
    ONCE_SCENE_VAULT_FIRST = 0x8,       // sequence 0x39A
    ONCE_SCENE_VAULT_SECOND = 0x10,     // sequence 0x39B
};
#define SEQUENCE_FIRST_BOTTLE 0x348
#define SEQUENCE_LAST_BOTTLE 0x34A
#define SEQUENCE_VAULT_FIRST 0x39A
#define SEQUENCE_VAULT_SECOND 0x39B
#define SOUND_LAST_BOTTLE_RECORDED 0x6A
#define SOUND_LAST_BOTTLE_COLLECTED 0x21

// The vault's state walker keys: at rest, each of the three dials selected and turned up or down,
// opening and open; a dial's own walker rests on VAULT_KEY_DIGIT0 plus its digit.
enum VaultWalkerKey {
    VAULT_KEY_REST = 0x384,
    VAULT_KEY_DIAL0 = 0x385,
    VAULT_KEY_DIAL0_UP = 0x386,
    VAULT_KEY_DIAL0_DOWN = 0x387,
    VAULT_KEY_DIAL1 = 0x388,
    VAULT_KEY_DIAL1_UP = 0x389,
    VAULT_KEY_DIAL1_DOWN = 0x38A,
    VAULT_KEY_DIAL2 = 0x38B,
    VAULT_KEY_DIAL2_UP = 0x38C,
    VAULT_KEY_DIAL2_DOWN = 0x38D,
    VAULT_KEY_OPENING = 0x38E,
    VAULT_KEY_OPEN = 0x38F,
    VAULT_KEY_DIGIT0 = 0x390,
};
#define VAULT_DIAL_COUNT 3
#define VAULT_DIAL_OBJECT_ID 0x37A
#define VAULT_REACTION_GROUP_COUNT 6
// VAULT_REWARD_ALL widened to a long, as StartVault tests the reward against it.
#define VAULT_REWARD_ALL_MASK ((long)(u32)VAULT_REWARD_ALL)

// What the pad asks of the vault's dials.
enum VaultDialMove {
    VAULT_MOVE_NONE = -1,
    VAULT_MOVE_NEXT_DIAL = 0,
    VAULT_MOVE_PREVIOUS_DIAL = 1,
    VAULT_MOVE_UP = 2,
    VAULT_MOVE_DOWN = 3,
};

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

// Initialises an object set: the collider, and the set starts active.
void InitObjectSet(ObjectSet* self)
{
    InitCollider(self);
    self->activated = 1;
}

// Loads an object set: the collider and its member group, then gathers every child whose class
// carries OBJECT_SET_MEMBER_FLAG into the set's found list, resolving and starting each.
void LoadObjectSet(ObjectSet* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    FindOrBuildMemberGroup(&self->memberGroup, self);
    ListWalkFrame frame(&self->children);
    frame.cursor = (s32)self->children.head + frame.link;
    BaseObject* child = (BaseObject*)self->children.head;
    while (child != 0) {
        if (child->desc->flags & OBJECT_SET_MEMBER_FLAG) {
            s32 count = self->foundCount;
            self->found[count] = child;
            self->foundCount = count + 1;
            ResolveAndStartObject(child);
        }
        s32 next = *(s32*)frame.cursor;
        frame.cursor = next + frame.link;
        child = (BaseObject*)next;
    }
    *(s32*)&g_activeListFrames = frame.prev;
}

// After loading: adds the object each stored key names (AddObjectSetKey) to the found list.
void PostLoadObjectSet(ObjectSet* self)
{
    s32 i;

    PostLoadPlacedObject(self);
    for (i = 0; i < self->keyCount; i++) {
        void* member = FindFirstObjectByIdMode4(self->world, self->keys[i], self);
        if (member != 0) {
            self->found[self->foundCount++] = member;
        }
    }
}

// Starts an object set: the placed object, then each member (noting in f558 a member with an
// animation event of kind 19), and turns the set off when it is not attached.
void StartObjectSet(ObjectSet* self)
{
    s32 i;

    StartPlacedObject(self);
    for (i = 0; i < self->foundCount; i++) {
        void* member = self->found[i];
        if (HasAnimationEventKind19((Animation*)member)) {
            self->f558 = 1;
        }
        ResolveAndStartObject((BaseObject*)member);
    }
    if (((SlotTest*)self->desc)[OBJECT_SET_SLOT_ACTIVATION_STATE](self) == OBJECT_SET_DETACHED) {
        self->desc->removeFromParent(self);
    }
}

// Each frame: an active set the active collider's pickup reach touches (this frame by distance,
// or last frame by contact) is knocked loose: it flies off away from the collider and upward at
// the collider's velocity plus g_objectSetPushSpeed, and is collected.
void UpdateObjectSet(ObjectSet* self, f32 dt)
{
    Vec4 velocity;
    UpdateCollider(self, dt);
    s32 touched = self->contactLatched;
    self->contactLatched = 0;
    SwitchedCollider* active = (SwitchedCollider*)GetActiveSwitchedCollider();
    if (active == 0) {
        return;
    }
    if (((SlotTest*)self->desc)[OBJECT_SET_SLOT_ACTIVATION_STATE](self) != OBJECT_SET_ACTIVE) {
        return;
    }
    SwitchedColliderData* data = &active->data;
    if (data->pickupReachActive == 0) {
        return;
    }
    if (data->pickupReachObject == 0) {
        return;
    }
    if (touched == 0) {
        f32 reach = data->pickupReachRadius + self->reachBonus;
        u128 gap = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(data->pickupReachObject->worldPos));
        s32 outOfReach = reach * reach <= Vu0::ToFloatMoved(Vu0::Dot(gap, gap));
        if (outOfReach) {
            return;
        }
    }
    // Fly off: the reacher's velocity, plus the flat direction away from it at the push speed,
    // plus the lift upward; then collect.
    self->desc->reparent(self, 0);
    Vu0::Q(velocity) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(data->pickupReachObject->worldPos));
    velocity.z = 0.0f;
    u128 reacherVelocity = Vu0::Q(data->pickupReachObject->velocity);
    u128 pushSpeed = Vu0::ScalarAt(g_objectSetPushSpeed);
    Vu0::Q(velocity) = Vu0::MulAddX2(reacherVelocity, Vu0::NormalizeOr(Vu0::Q(velocity), Vu0::Q(g_zeroVector)), pushSpeed, Vu0::Q(g_unitZVector), Vu0::ScalarAt(g_objectSetLiftSpeed));
    self->desc02()->setVelocity(self, &velocity);
    ((SlotFn*)self->desc)[OBJECT_SET_SLOT_COLLECT](self);
}

// Collects an object set: calls slot 7, starts each member's seeked animation (last first),
// notifies the member group and sends script event OBJECT_SET_EVENT_COLLECTED.
void CollectObjectSet(ObjectSet* self)
{
    SlotFn slot7 = ((SlotFn*)self->desc)[7];
    slot7(self);
    s32 i = self->foundCount;
    i--;
    for (; i >= 0; i--) {
        (void)FindOrCreateSeekedAnimationPlayer(self->found[i], 0, 1, 0, 0.0f, 1.0f);
    }
    ((SlotFn*)self->desc)[OBJECT_SET_SLOT_NOTIFY_TARGET](self);
    (void)TriggerScriptEvent(self, OBJECT_SET_EVENT_COLLECTED, 0, 0);
}

// Slot 78: tells the set's member group (message kind 1, naming the set) that it was collected.
void NotifyObjectSetTarget(ObjectSet* self)
{
    BaseObject* group = (BaseObject*)self->memberGroup;
    if (group != 0) {
        SlotMessage msg;
        msg.kind = 1;
        msg.owner = self;
        group->desc->receiveMessage(group, &msg);
    }
}

// Slot 76: OBJECT_SET_DETACHED when the set is not attached, else ACTIVE or INACTIVE.
s32 GetObjectSetActivationState(ObjectSet* self)
{
    if (IsObjectAttached(self)) {
        return (self->activated != 0) ? OBJECT_SET_ACTIVE : OBJECT_SET_INACTIVE;
    }
    return OBJECT_SET_DETACHED;
}

// Appends a member's key to the set's keys (resolved by PostLoadObjectSet).
void AddObjectSetKey(ObjectSet* self, s32 key)
{
    self->keys[self->keyCount++] = key;
}

// Passes the notification on. For kind 5 it marks the members the message names, and when the
// message is the player's state animation player it stops listening to the player (slot 24)
// and sets done598.
void HandleObjectSetNotification(ObjectSet* self, s32 msg, ObjectMessage* message)
{
    (void)HandlePlacedObjectNotification(self, msg, message);
    if (msg == 5) {
        for (s32 i = 0; i < self->foundCount; i++) {
            if (message->key == (s32)self->found[i]) {
                self->marks588[i] = 1;
            }
        }
        Player* player = g_player;
        if (player != 0) {
            if (message == player->stateAnimPlayer) {
                player->desc->removeListener(player, self);
                self->done598 = 1;
            }
        }
    }
}

// An object set may touch only objects of the two contact classes.
s32 TestObjectSetMayContact(ObjectSet* self, void* other)
{
    if (IsObjectOfKind((BaseObject*)other, OBJECT_SET_CONTACT_CLASS_A) != 0 || IsObjectOfKind((BaseObject*)other, OBJECT_SET_CONTACT_CLASS_B) != 0) {
        return 1;
    }
    return 0;
}

// On contact: latches the touch (read by UpdateObjectSet next frame) when the other end of the
// contact pair is part of the active collider's pickup reach object.
void LatchObjectSetContact(ObjectSet* self, BodyContact* contact, s32 side)
{
    SwitchedColliderData* data = GetActiveSwitchedColliderData();
    if (data->pickupReachObject == 0) return;
    if (IsObjectDescendantOf(contact->end[1 - side].part, data->pickupReachObject) != 0) {
        self->contactLatched = 1;
    }
}

// Initialises a flagged object set: the object set, and a free bit of the flag table for it.
void InitFlaggedObjectSet(FlaggedObjectSet* self)
{
    InitObjectSet(self);
    self->flagIndex = TakeFlagTableIndex(&g_flagTable);
}

// Copies the collider but keeps this set's own flag index.
void CopyFlaggedObjectSet(FlaggedObjectSet* self, FlaggedObjectSet* src)
{
    s32 flagIndex = self->flagIndex;
    CopyCollider(self, src);
    self->flagIndex = flagIndex;
}

// The object set's activation state, but an active set whose flag bit is set (collected
// already) counts as detached.
s32 GetFlaggedObjectSetActivationState(FlaggedObjectSet* self)
{
    s32 state = GetObjectSetActivationState(self);
    if (state == OBJECT_SET_ACTIVE) {
        state = TestFlagTableBit(&g_flagTable, self->flagIndex) ? OBJECT_SET_DETACHED : state;
    }
    return state;
}

// Collects a flagged object set, setting its flag bit so it stays collected.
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

// Starts a state walker group: gathers its walker objects (its state walker objects, then those
// its ids name, up to STATE_WALKER_GROUP_MAX) and starts a state walker for each and for itself,
// all heading to STATE_WALKER_GROUP_KEY_SET when the current episode has the group's flag bit
// (MarkEpisodeVisited sets bits 1 to 4), else to STATE_WALKER_GROUP_KEY_UNSET.
void StartStateWalkerGroup(StateWalkerGroup* self)
{
    StartPlacedObject(self);
    self->objectCount = GatherObjectsById(self->world, 1, STATE_WALKER_OBJECT_CLASS, self, STATE_WALKER_GROUP_MAX, self->objects);
    s32 i;
    StateWalkerObject* object;
    for (i = 0; i < self->idCount; i++) {
        object = (StateWalkerObject*)FindFirstObjectById(self->world, 4, self->ids[i], self);
        if (object != 0) {
            u32 count = self->objectCount;
            if (count < STATE_WALKER_GROUP_MAX) {
                self->objects[count] = (void*)object;
                self->objectCount = count + 1;
            }
        }
    }
    s32 startKey = (g_currentEpisode->flags & self->flagMask) ? STATE_WALKER_GROUP_KEY_SET : STATE_WALKER_GROUP_KEY_UNSET;
    for (i = 0; i < self->objectCount; i++) {
        object = (StateWalkerObject*)self->objects[i];
        object->walker = CreateStateWalker((StateGraph*)object->stateGraph, object, -1, 0);
        SetStateWalkerTarget((StateWalker*)object->walker, startKey);
    }
    self->walker = CreateStateWalker((StateGraph*)self->graph, self, -1, 0);
    SetStateWalkerTarget((StateWalker*)self->walker, startKey);
}

// Sets the episode flag the group follows: bit number bit + 1.
void SetStateWalkerGroupMaskBit(StateWalkerGroup* self, u32 bit)
{
    self->flagMask = 1 << (bit + 1);
}

// Appends the id of a walker object to the group (at most STATE_WALKER_GROUP_MAX).
void AddStateWalkerGroupId(StateWalkerGroup* self, void* id)
{
    u32 count = self->idCount;
    if (count < STATE_WALKER_GROUP_MAX) {
        self->ids[count] = (s32)id;
        self->idCount = count + 1;
    }
}

// Asks the player, if there is one, to activate the group's walker (QueuePlayerWalkerActivation).
void QueueWalkerActivationOnPlayer(StateWalkerGroup* group)
{
    if (g_player != 0) {
        (void)QueuePlayerWalkerActivation(g_player, group);
    }
}

// Initialises a clue bottle: the object set, and the next number among the level's bottles.
void InitClueBottle(ClueBottle* self)
{
    InitObjectSet(self);
    self->bottleNumber = self->world->clueBottleCount++;
}

// Loads a clue bottle: the object set and its link, then gathers its bob keyframes, the objects
// CLUE_BOTTLE_KEYFRAME_FIRST onward up to the first missing one, starting each.
void LoadClueBottle(ClueBottle* self, BufferedStream* stream)
{
    LoadObjectSet(self, stream);
    s32 id = CLUE_BOTTLE_KEYFRAME_FIRST;
    ResolveObjectLinks(self, 1, g_clueBottleLinks);
    self->keyframes = AllocateFrontMemory((CLUE_BOTTLE_KEYFRAME_END - CLUE_BOTTLE_KEYFRAME_FIRST) * sizeof(void*));
    while (id < CLUE_BOTTLE_KEYFRAME_END) {
        void* keyframe = FindFirstObjectById(self->world, 1, id, self);
        if (keyframe == 0) {
            break;
        }
        s32 count = self->keyframeCount;
        id++;
        ((void**)self->keyframes)[count] = keyframe;
        self->keyframeCount = count + 1;
        ResolveAndStartObject((BaseObject*)keyframe);
    }
}

// Copies the collider but keeps this bottle's own number.
void CopyClueBottle(ClueBottle* self, ClueBottle* src)
{
    s32 bottleNumber = self->bottleNumber;
    CopyCollider(self, src);
    self->bottleNumber = bottleNumber;
}

// Starts a clue bottle: a random spin angle, rate and direction and a jittered bob; a bottle the
// level record has found is turned off. While the running code's checksum has failed
// (g_memoryChecksumFailed), a bottle is also turned off about one time in five, and if it was
// found it is quietly lost again: its bit is cleared and the count drops.
void StartClueBottle(ClueBottle* self)
{
    StartObjectSet(self);
    self->spinAngle = RandomFloatInRange(-3.14159274f, 3.14159274f);
    self->spinSpeed = RandomFloatInRange(g_clueBottleSpinRange[0], g_clueBottleSpinRange[1]);
    if (RandomIntInRange(0, 1) != 0) {
        self->spinSpeed = -self->spinSpeed;
    }
    f32 jitter = RandomFloatInRange(g_clueBottleBobJitterRange[0], g_clueBottleBobJitterRange[1]);
    self->halfCycle = self->halfCycle * jitter;
    self->cycleTime = RandomFloatInRange(0.0f, self->halfCycle + self->halfCycle);

    {
        s32 number = self->bottleNumber;
        s32 mask = 1 << (number & 7);
        if (g_currentLevel->clueBottleBits[number / 8] & mask) {
            self->desc->removeFromParent(self);
        }
    }

    if (g_memoryChecksumFailed != 0) {
        if (RandomIntInRange(0, 100) < 20) {
            LevelRecord* level = g_currentLevel;
            s32 number = self->bottleNumber;
            s32 mask = 1 << (number & 7);
            if (level->clueBottleBits[number / 8] & mask) {
                level->clueBottleBits[number / 8] = level->clueBottleBits[number / 8] & ~mask;
                level->clueBottlesFound--;
            }
            self->desc->removeFromParent(self);
        }
    }
}

// Slot 17 of the clue bottle: the object set's update, and with the reward at bit 0x20000 of
// g_vaultRewardTable a bottle within g_clueBottleReachRadius of the pickup reach is collected
// unless it is moving away from the reacher faster than 50.
// The reach test reads the target's position at the use (*(const u128*)&...), not through Q's
// reference: the reference's address is a pseudo that CSE then reuses for the &target->worldPos
// passed after the test, where retail forms it afresh (docs/TOOLCHAIN.md, "CSE").
void UpdateClueBottle(ClueBottle* self, f32 dt)
{
    Vec4 targetMotion;
    Vec4 bottleMotion;
    UpdateObjectSet(self, dt);
    if ((GetUsableVaultRewards() & 0x20000) == 0) {
        return;
    }
    if (((SlotTest*)self->desc)[OBJECT_SET_SLOT_ACTIVATION_STATE](self) != OBJECT_SET_ACTIVE) {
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
    // The bottle's motion relative to the reacher, along the direction away from it.
    ComputeObjectMotionInFrame(target, 0, &target->worldPos, &targetMotion, 0, 0, 0);
    ComputeObjectMotionInFrame(self, 0, &self->worldPos, &bottleMotion, 0, 0, 0);
    u128 relativeMotion = Vu0::Sub(Vu0::Q(bottleMotion), Vu0::Q(targetMotion));
    u128 away = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(data->pickupReachObject->worldPos));
    u128 awayDir = Vu0::NormalizeOrMoved(away, Vu0::Q(g_zeroVector));
    if (Vu0::ToFloat(Vu0::Dot(relativeMotion, awayDir)) > -50.0f) {
        ((SlotFn*)self->desc)[OBJECT_SET_SLOT_COLLECT](self);
    }
}

// Records a clue bottle found (the end of its collect effect): its bit and the count in the level
// record, once. The first bottle ever and the last bottle of a level each start their scene
// once (remembered in GameProgress::optionFlags), and the last one plays its sound.
void RecordClueBottleFound(ClueBottle* self)
{
    LevelRecord* level = g_currentLevel;
    s32 number = self->bottleNumber;
    u8* bits = level->clueBottleBits;
    s32 byte = number / 8;
    bits += byte;
    s32 current = *bits;
    s32 mask = 1 << (number & 7);
    if ((current & mask) == 0) {
        *bits = (u8)(current | mask);
        level->clueBottlesFound++;
    }
    s32 found = g_currentLevel->clueBottlesFound;
    s32 sequenceId = -1;
    s32 onceFlag = 0;
    // Not yet seen, written as a flip of the bit: (flags & bit) == 0 tests it without the xori
    // retail has.
    if (((g_saveData->optionFlags ^ ONCE_SCENE_FIRST_BOTTLE) & ONCE_SCENE_FIRST_BOTTLE) != 0) {
        if (found > 0) {
            sequenceId = SEQUENCE_FIRST_BOTTLE;
            onceFlag = ONCE_SCENE_FIRST_BOTTLE;
        }
    } else if ((g_saveData->optionFlags & ONCE_SCENE_LAST_BOTTLE) == 0 && found >= g_currentWorld->clueBottleCount) {
        sequenceId = SEQUENCE_LAST_BOTTLE;
        onceFlag = ONCE_SCENE_LAST_BOTTLE;
    }
    if (found >= g_currentWorld->clueBottleCount) {
        StartSoundEffect(SOUND_LAST_BOTTLE_RECORDED, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    }
    g_saveData->optionFlags = g_saveData->optionFlags | onceFlag;
    StepSequence* scene = (StepSequence*)FindFirstObjectById(g_currentWorld, 1, sequenceId, 0);
    if (scene != 0) {
        ChooseStepSequenceState(scene);
    }
}

// Slot 77: collects a clue bottle: shows the bottle counter and starts the collect effect at the
// bottle's anchor (with its sound for the level's last bottle), which ends in
// RecordClueBottleFound, or records it at once when no effect is free; then collects the set.
void CollectClueBottle(ClueBottle* self)
{
    Quad16 effectPos;
    CounterCaption* counter = &g_clueBottleCaption;
    counter->vt->show(counter);
    Effect* effect = CreateEffect(0x10, 0);
    if (effect != 0) {
        if (g_currentLevel->clueBottlesFound + 1 >= g_currentWorld->clueBottleCount) {
            f32 zero = 0.0f;
            StartSoundEffect(SOUND_LAST_BOTTLE_COLLECTED, 0, 0, 0, 3000.0f, 300.0f, 1.0f, zero, zero, 0, 0);
        }
        effect->source = self;
        effect->params = &g_clueBottleEffectParams;
        TransformPointBetweenFrames(self, 0, &((PlacedObject*)self->anchorObject)->pos, (Vec4*)&effectPos);
        effect->vt->init(effect, &effectPos, 1.0f, 0);
        effect->objectBits = *(s32*)&self->anchorObject;
    } else {
        RecordClueBottleFound(self);
    }
    CollectObjectSet(self);
}

// Collects the clue bottle through its slot 77 (a script function).
void CallCollectClueBottle(ClueBottle* self)
{
    ((SlotFn*)self->desc)[OBJECT_SET_SLOT_COLLECT](self);
}

// Marks a clue bottle found without its effect (CollectAllClueBottles): turns it off, sets its bit
// and the count (once), starts its members' seeked animations and sends the collected event.
void MarkClueBottleFound(ClueBottle* self)
{
    self->desc->removeFromParent(self);
    s32 number = self->bottleNumber;
    LevelRecord* level = g_currentLevel;
    s32 byte = number / 8;
    u8 current = level->clueBottleBits[byte];
    s32 mask = 1 << (number & 7);
    if (!(current & mask)) {
        level->clueBottleBits[byte] = current | mask;
        level->clueBottlesFound = level->clueBottlesFound + 1;
    }
    s32 i = self->foundCount;
    i--;
    while (i >= 0) {
        FindOrCreateSeekedAnimationPlayer(self->found[i], 0, 1, 0, 0.0f, 1.0f);
        i--;
    }
    TriggerScriptEvent(self, OBJECT_SET_EVENT_COLLECTED, 0, 0);
}

// Whether the level record has this bottle found (a script query).
void GetClueBottleFound(ClueBottle* self, s32* found)
{
    s32 number = self->bottleNumber;
    s32 byte = number / 8;
    s32 bit = number & 7;
    u8 bits = g_currentLevel->clueBottleBits[byte];
    s32 mask = 1;
    mask <<= bit;
    *found = (bits & mask) != 0;
}

// Slot 48 of the clue bottle: the collider's pending impulse.
void ApplyClueBottlePendingImpulse(ClueBottle* self, s32 moved)
{
    ApplyColliderPendingImpulse(self, moved);
}

// A knock (OBJECT_EVENT_FLAG_KNOCK) shakes the bottle loose: slot 25 and the collider anchors
// reset; then the event is handled, and a strike (OBJECT_EVENT_FLAG_STRIKE) collects it.
s32 HandleClueBottleObjectEvent(ClueBottle* self, ObjectEvent* event)
{
    if (event->eventFlags & OBJECT_EVENT_FLAG_KNOCK) {
        ((SlotFnInt)((void**)self->desc)[25])(self, 0);
        SetColliderAnchors(self, 0, 0, 3, 0);
    }
    HandleObjectEvent(self, event);
    if (event->eventFlags & OBJECT_EVENT_FLAG_STRIKE) {
        ((SlotFn)((void**)self->desc)[OBJECT_SET_SLOT_COLLECT])(self);
    }
    return 1;
}

// A 4x4 matrix as four rows (Mat4A without its alignment).
struct SpinFrame4 {
    Vec4 r[4];
};

// A clue bottle's bob keyframe object: its position and rotation.
struct SpinKeyframe {
    u8 pad00[0x40];
    u8 pos[0x10];           // 0x40
    u8 rot[0x10];           // 0x50
};

// out = a times b, row by row.
static inline void MulRotation(Mat3* out, const Mat3& a, const Mat3& b)
{
    Mat3 product;
    Vec4 row0Out;
    Vec4 row1Out;
    Vec4 row2Out;
    const u128* rows = (const u128*)&a;
    u128 row0 = rows[0];
    u128 row1 = rows[1];
    u128 row2 = rows[2];
    Vu0::Q(row0Out) = Vu0::RotateRows(row0, row1, row2, Vu0::Q(b.r[0]));
    product.r[0] = row0Out;
    Vu0::Q(row1Out) = Vu0::RotateRows(row0, row1, row2, Vu0::Q(b.r[1]));
    product.r[1] = row1Out;
    Vu0::Q(row2Out) = Vu0::RotateRows(row0, row1, row2, Vu0::Q(b.r[2]));
    product.r[2] = row2Out;
    *out = product;
}

// Slot 36 of the clue bottle: its transform for the frame. The bottle turns about the vertical
// by its spin (kept upright when it has a parent), and bobs by stepping forward then back
// through its keyframe objects over each cycle of twice halfCycle.
// `unused` keeps retail's frame size.
void SpinClueBottleTransform(ClueBottle* self, void* camera, void* transformIn)
{
    Mat3 spin;
    Mat3 turned;
    SpinFrame4 transform;
    Vec4 unused;
    if (self->flags & ((u64)0x8000 << 17)) {
        return;
    }
    self->spinAngle = self->spinAngle + self->spinSpeed * g_gameClock.dt;
    BuildAxisAngleMatrix(&g_unitZVector, self->spinAngle, &spin);
    MulRotation(&turned, *&self->worldRot, spin);
    if (self->parent != 0) {
        RotateMatrixUpright(&turned, 0, &turned);
    }
    BuildPlacedObjectTransform(self, (Quad16*)transformIn, (ScaledTransform*)&transform);
    BuildMatrixFromRotationAndTranslation(&self->worldPos, &turned, (Mat4A*)&transform);
    if (self->keyframeCount > 0) {
        SpinFrame4 bob;
        self->cycleTime = self->cycleTime + g_gameClock.dt;
        while (self->halfCycle + self->halfCycle <= self->cycleTime) {
            self->cycleTime = self->cycleTime - (self->halfCycle + self->halfCycle);
        }
        // Forward through the keyframes in the first half of the cycle, back in the second.
        s32 index = (s32)((f32)self->keyframeCount * self->cycleTime / self->halfCycle);
        if (index >= self->keyframeCount) {
            s32 twice = self->keyframeCount * 2;
            s32 past = index + 1;
            index = twice - past;
        }
        SpinKeyframe* keyframe = ((SpinKeyframe**)self->keyframes)[index];
        BuildMatrixFromRotationAndTranslation((const Vec4*)keyframe->pos, (const Mat3*)keyframe->rot, (Mat4A*)&bob);
        *(Mat4A*)&transform = MultiplyMatrices(*(Mat4A*)&transform, *(Mat4A*)&bob);
    }
    ApplyPlacedObjectTransform(self, (Camera*)camera, (ScaledTransform*)&transform);
}

// The code ending in Up ("Collect All Clue Bottles in Current Level"): marks every clue bottle
// of the level found (up to 256, last first), turns off the holder a bottle sits in, then shows
// the bottle counter.
void CollectAllClueBottles(void)
{
    void* bottles[0x100];
    s32 i = GatherObjectsById(g_currentWorld, 0x105, CLUE_BOTTLE_CLASS, 0, 0x100, bottles) - 1;
    // Walked by index and by slot pointer together, each use reading the slot again, as retail
    // does: a for over bottles[i], or the bottle held in a local, saves one register fewer.
    if (i >= 0) {
        BaseObject** slot = (BaseObject**)(i * 4 + (s32)bottles);  // &bottles[i] adds in the other order
        do {
            MarkClueBottleFound((ClueBottle*)*slot);
            if ((*slot)->parent != 0) {
                if (IsObjectOfKind((*slot)->parent, CLUE_BOTTLE_HOLDER_CLASS) != 0) {
                    BaseObject* holder = (*slot)->parent;
                    holder->desc->removeFromParent(holder);
                }
            }
            i--;
            slot--;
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
    s64 all = (u32)VAULT_REWARD_ALL;
    if ((g_saveData->vaultRewards & all) == all) {
        return 0;
    }
    if (ComputeCompletedGoals() & LEVEL_FLAG_KEY) {
        return 0;
    }
    // Kept as a flag cleared on a mismatch: returning (withReward & all) == all compiles
    // differently.
    GameProgress* save = g_saveData;
    s64 withReward = save->vaultRewards | reward;
    s32 locked = 1;
    if ((withReward & all) ^ all) {
        locked = 0;
    }
    return locked;
}

// Marks an episode (GameProgress::episodes[index], the current one for -1) and every level in it
// visited, as entering them does (EnterLevel), and sets bits 0 to 4 of the episode's flags (bits
// 1 to 4 are the ones state walker groups follow, StartStateWalkerGroup).
void MarkEpisodeVisited(s32 index)
{
    if (index == -1) index = g_saveData->episodeIndex;
    EpisodeRecord* episode = &g_saveData->episodes[index];
    LevelRecord* level = episode->levels;
    LevelRecord* end = episode->levels + sizeof(episode->levels) / sizeof(episode->levels[0]);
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

// Starts one of the vault's dials: finds its digit wheel (VAULT_DIAL_OBJECT_ID) under the vault,
// starts it, and starts its walker on the given key (VAULT_KEY_DIGIT0, the digit 0).
void StartVaultDial(VaultDial* self, s32 startKey)
{
    self->object = FindFirstObjectById(g_currentWorld, 0x101, VAULT_DIAL_OBJECT_ID, (void*)self->owner);
    ResolveAndStartObject(self->object);
    self->walker = CreateStateWalker((StateGraph*)self->object, (void*)self->owner, startKey, 0);
}

// Starts a vault: resolves its links, starts its three dials on the digit 0 and its walker at
// rest. An opened vault (LEVEL_FLAG_VAULT) goes straight to open and stays. Otherwise it becomes
// the world's vault, finds its reaction groups' lines (a random start in each) and its extra and
// trigger objects (listening to the trigger), and picks its reward: the police file in Paris
// (level 0x003); the episode's blueprints when two of its vaults are open already; else the
// first page Sly lacks, from Dive on. Last it finds the reward's row of g_vaultRewardTable.
void StartVault(Vault* self)
{
    u32 i;
    StartPlacedObject(self);
    ResolveObjectLinks(self, sizeof(g_vaultLinks.e) / sizeof(g_vaultLinks.e[0]), g_vaultLinks.e);
    for (i = 0; i < VAULT_DIAL_COUNT; i++)
        StartVaultDial(&self->dials[i], VAULT_KEY_DIGIT0);
    StateWalker* walker = CreateStateWalker((StateGraph*)self->stateGraph, self, VAULT_KEY_REST, 1);
    self->rewardIndex = -1;
    self->stateWalker = walker;

    if (g_currentLevel->bits & LEVEL_FLAG_VAULT) {
        SetStateWalkerTarget(walker, VAULT_KEY_OPEN);
        return;
    }
    self->world->vault = self;
    for (s32 g = 0; g < VAULT_REACTION_GROUP_COUNT; g++) {
        VaultReactionGroup* group = &self->reactionGroups[g];
        for (s32 k = 0; k < group->count; k++) {
            BaseObject* line = FindFirstObjectByIdMode4(self->world, group->keys[k], self);
            if (line) {
                group->list[group->n++] = line;
            }
        }
        if (group->n > 0)
            group->pick = RandomIntInRange(0, group->n - 1);
    }
    self->extraObject = (void*)FindFirstObjectByIdMode4(self->world, self->extraId, self);
    self->triggerObject = FindFirstObjectByIdMode4(self->world, self->triggerId, self);
    BaseObject* trigger = (BaseObject*)self->triggerObject;
    if (trigger)
        trigger->desc->addListener(trigger, self);
    if (((g_saveData->episodeIndex << 8) | g_saveData->levelIndex) == 3) {
        self->reward = VAULT_REWARD_POLICE_FILE;
    } else {
        GetEpisodeBlueprintsReward((u32*)&self->reward);
        if (self->reward & VAULT_REWARD_ALL_MASK) {
            // The blueprints only from the episode's third vault.
            s32 openVaults = 0;
            LevelRecord* level = g_currentEpisode->levels;
            LevelRecord* end = level + sizeof(g_currentEpisode->levels) / sizeof(g_currentEpisode->levels[0]);
            do {
                if (level->flags & LEVEL_FLAG_VAULT)
                    openVaults++;
                level++;
            } while (level < end);
            if (openVaults != 2)
                self->reward = 0;
        }
        if ((self->reward & VAULT_REWARD_ALL_MASK) == 0) {
            // The first page Sly lacks, Dive upward.
            self->reward = VAULT_REWARD_DIVE;
            if (g_saveData->vaultRewardBits & VAULT_REWARD_DIVE) {
                do {
                    self->reward = self->reward << 1;
                } while ((self->reward & VAULT_REWARD_ALL_MASK) && (g_saveData->vaultRewardBits & self->reward));
            }
            self->reward &= VAULT_REWARD_ALL;
        }
    }
    if ((self->reward & VAULT_REWARD_ALL_MASK) == 0)
        return;
    // The reward's row in g_vaultRewardTable (its label and sequence), -1 when none.
    self->rewardIndex = 0;
    if (g_vaultRewardTable[0] != (s32)self->reward) {
        do {
            self->rewardIndex++;
            if (self->rewardIndex >= (s32)(sizeof(g_vaultRewardTable) / sizeof(g_vaultRewardTable[0]))) {
                self->rewardIndex = -1;
                return;
            }
        } while (g_vaultRewardTable[self->rewardIndex] != (s32)self->reward);
    }
    if (self->rewardIndex >= (s32)(sizeof(g_vaultRewardTable) / sizeof(g_vaultRewardTable[0])))
        self->rewardIndex = -1;
}

// Appends a line (a step sequence) to the vault's queue when there is one; ControlVaultDials
// plays the queue one line at a time.
static inline void QueueVaultLine(Vault* self, void* line)
{
    if (line != 0) {
        s32 count = self->queueCount;
        self->queue[count] = line;
        self->queueCount = count + 1;
    }
}

// Turning to the vault (active set) or away from it. On: the walker goes to the first dial
// (unless already open), and the first two vaults ever queue their instructions (remembered in
// GameProgress::optionFlags) before the extra object's line. Off: the walker rests, the queue is
// cleared, and once every vault is opened the screen fades out to "The Thievius Raccoonus" movie
// and the credits (FadeOutToGoalMovie).
void HandleVaultActivation(Vault* self, void* active)
{
    s32 key;
    s32 flags;

    GetStateWalkerTargetKey(self->stateWalker, &key);
    if (key == -1) {
        GetStateWalkerCurrentKey(self->stateWalker, &key);
    }
    if (active != 0) {
        if (key != VAULT_KEY_OPEN) {
            SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL0);
        }
        ResetPadStepRepeat(&g_padRecord);
        flags = g_saveData->optionFlags;
        if ((flags & ONCE_SCENE_VAULT_FIRST) == 0) {
            QueueVaultLine(self, FindFirstObjectByIdMode4(g_currentWorld, SEQUENCE_VAULT_FIRST, self));
        } else if ((flags & ONCE_SCENE_VAULT_SECOND) == 0) {
            QueueVaultLine(self, FindFirstObjectByIdMode4(g_currentWorld, SEQUENCE_VAULT_SECOND, self));
        }
        QueueVaultLine(self, self->extraObject);
        if (g_player != 0) {
            self->data = g_player->data;
            self->charmLossObject = g_player->charmLossObject;
        }
    } else {
        if (key != VAULT_KEY_OPEN) {
            SetStateWalkerTarget(self->stateWalker, VAULT_KEY_REST);
        }
        self->queueCount = 0;
        if ((ComputeCompletedGoals() & LEVEL_FLAG_VAULT) != 0) {
            FadeOutToGoalMovie(LEVEL_FLAG_VAULT);
        }
    }
}

// Each frame Sly works the vault: the combination lock. Left and right (or Square and Circle)
// pick a dial, up and down (or Triangle and Cross) turn it; when the three dials rest on the
// combination's digits, hundreds first, the vault opens (OpenVault). Once opening is done and its
// lines have played it settles open and selects the move just earned in the power-up menu, and
// once open Sly is the active collider again. The queued lines play one at a time.
void ControlVaultDials(Vault* self, PadRecord* pad, f32 dt)
{
    s32 current;
    s32 target;

    GetStateWalkerCurrentKey(self->stateWalker, &current);
    GetStateWalkerTargetKey(self->stateWalker, &target);
    s32 key = target == -1 ? current : target;
    if (current == VAULT_KEY_OPEN) {
        ActivateSwitchedCollider(g_player);
        return;
    }
    if (current == VAULT_KEY_OPENING && target == current) {
        if (self->queueCount == 0 && g_activeStepSequence == 0) {
            SetStateWalkerTarget(self->stateWalker, VAULT_KEY_OPEN);
            switch (self->reward) {
            case VAULT_REWARD_DIVE:
            case VAULT_REWARD_DIVE_COLLECTION:
                SelectPowerUp(POWER_UP_DIVE);
                break;
            case VAULT_REWARD_FAST:
                SelectPowerUp(POWER_UP_FAST);
                break;
            case VAULT_REWARD_SLOW_MOTION:
            case VAULT_REWARD_PERPETUAL_SLOW:
                SelectPowerUp(POWER_UP_SLOW);
                break;
            case VAULT_REWARD_ROLL:
            case VAULT_REWARD_ELECTRIC_ROLL:
                SelectPowerUp(POWER_UP_ROLL);
                break;
            case VAULT_REWARD_DECOY:
                SelectPowerUp(POWER_UP_DECOY);
                break;
            case VAULT_REWARD_STUN:
                SelectPowerUp(POWER_UP_STUN);
                break;
            case VAULT_REWARD_MINE:
                SelectPowerUp(POWER_UP_MINE);
                break;
            }
        }
    } else if (target != VAULT_KEY_OPEN) {
        if (target == VAULT_KEY_OPENING)
            return;
        s32 move = VAULT_MOVE_NONE;
        s32 stepX = GetPadHorizontalStep(pad);
        s32 stepY = GetPadVerticalStep(pad);
        if (stepX < 0)
            move = VAULT_MOVE_PREVIOUS_DIAL;
        else if (stepX > 0)
            move = VAULT_MOVE_NEXT_DIAL;
        else if (stepY < 0)
            move = VAULT_MOVE_UP;
        else if (stepY > 0)
            move = VAULT_MOVE_DOWN;
        else if (pad->flags & PAD_BUTTON_CIRCLE)
            move = VAULT_MOVE_NEXT_DIAL;
        else if (pad->flags & PAD_BUTTON_SQUARE)
            move = VAULT_MOVE_PREVIOUS_DIAL;
        else if (pad->flags & PAD_BUTTON_TRIANGLE)
            move = VAULT_MOVE_UP;
        else if (pad->flags & PAD_BUTTON_CROSS)
            move = VAULT_MOVE_DOWN;
        ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE | PAD_BUTTON_CIRCLE | PAD_BUTTON_CROSS | PAD_BUTTON_SQUARE);
        // Each dial's three keys: selected, turning up, turning down.
        switch (move) {
        case VAULT_MOVE_NEXT_DIAL:
            if (key < VAULT_KEY_DIAL0)
                break;
            if (key < VAULT_KEY_DIAL1)
                SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL1);
            else if (key < VAULT_KEY_DIAL2)
                SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL2);
            break;
        case VAULT_MOVE_PREVIOUS_DIAL:
            if (key < VAULT_KEY_DIAL1)
                break;
            if (key < VAULT_KEY_DIAL2)
                SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL0);
            else if (key < VAULT_KEY_OPENING)
                SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL1);
            break;
        case VAULT_MOVE_UP:
            switch (key) {
            case VAULT_KEY_DIAL0:
            case VAULT_KEY_DIAL0_UP:
            case VAULT_KEY_DIAL0_DOWN:
                SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL0_UP);
                break;
            case VAULT_KEY_DIAL1:
            case VAULT_KEY_DIAL1_UP:
            case VAULT_KEY_DIAL1_DOWN:
                SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL1_UP);
                break;
            case VAULT_KEY_DIAL2:
            case VAULT_KEY_DIAL2_UP:
            case VAULT_KEY_DIAL2_DOWN:
                SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL2_UP);
                break;
            }
            break;
        case VAULT_MOVE_DOWN:
            switch (key) {
            case VAULT_KEY_DIAL0:
            case VAULT_KEY_DIAL0_UP:
            case VAULT_KEY_DIAL0_DOWN:
                SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL0_DOWN);
                break;
            case VAULT_KEY_DIAL1:
            case VAULT_KEY_DIAL1_UP:
            case VAULT_KEY_DIAL1_DOWN:
                SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL1_DOWN);
                break;
            case VAULT_KEY_DIAL2:
            case VAULT_KEY_DIAL2_UP:
            case VAULT_KEY_DIAL2_DOWN:
                SetStateWalkerTarget(self->stateWalker, VAULT_KEY_DIAL2_DOWN);
                break;
            }
            break;
        }
        // Each dial at rest on its digit of the combination, the first dial the hundreds.
        s32 i = 0;
        s32 code = self->combination;
        for (; i < VAULT_DIAL_COUNT; i++, code *= 10) {
            VaultDial* dial = &self->dials[i];
            s32 dialTarget;
            s32 dialKey;
            GetStateWalkerTargetKey(dial->walker, &dialTarget);
            if (dialTarget != -1)
                break;
            GetStateWalkerCurrentKey(dial->walker, &dialKey);
            if (dialKey - VAULT_KEY_DIGIT0 != code / 100 % 10)
                break;
        }
        if (i >= VAULT_DIAL_COUNT && (g_currentLevel->flags & LEVEL_FLAG_VAULT) == 0) {
            OpenVault(self);
            return;
        }
    }
    if (self->queueCount > 0 && g_activeStepSequence == 0) {
        ChooseStepSequenceState((StepSequence*)self->queue[0]);
        self->queueCount--;
        CopyMemory(&self->queue[0], &self->queue[1], self->queueCount * sizeof(self->queue[0]));
    }
}

// The notification kind the vault's trigger object sends when Sly steps on it [inference: from
// seatsPlayer's use]; message[1] names the sender.
#define VAULT_NOTIFY_TRIGGER_STEP 12
// Any episode's blueprints (VAULT_REWARD_BLUEPRINTS_1..4).
#define VAULT_REWARD_BLUEPRINTS_ANY 0xF0000000

// Notification handler of the vault: after the base handler, the trigger object's step either puts
// Sly at the vault (when seatsPlayer is set) or plays the next line of a reaction group chosen by
// the share of the level's clue bottles found: under half, under 80 percent, more, all but one
// (only before any blueprints), all, or all with the last vault still locked (IsLastVaultLocked).
void HandleVaultNotification(Vault* self, s32 kind, s32* message)
{
    HandleSwitchedColliderNotification(self, kind, message);
    if (kind == VAULT_NOTIFY_TRIGGER_STEP && message[1] == (s32)self->triggerObject) {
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
            } else if ((g_saveData->vaultRewardBits & VAULT_REWARD_BLUEPRINTS_ANY) == 0) {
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
            // Replay the group's next line: clear its played mark first.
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
void AddVaultReactionKey(Vault* self, u32 reaction, s32 key)
{
    VaultReactionGroup* group = &self->reactionGroups[reaction];
    u32 count = group->count;
    if (count < 4) {
        group->keys[count] = key;
        group->count = count + 1;
    }
}

// GameProgress::optionFlags bits OpenVault sets on the first and the second vault opened
// [inference: their only setter].
#define SAVE_OPTION_FIRST_VAULT_OPENED 0x8
#define SAVE_OPTION_SECOND_VAULT_OPENED 0x10
// What OpenVault starts once a vault with a reward opens: the object of class 0x101 with one of
// these ids, the Police File's own sequence or every other vault's.
#define VAULT_OPENED_SEQUENCE_CLASS 0x101
#define VAULT_OPENED_SEQUENCE_POLICE_FILE 0x37E
#define VAULT_OPENED_SEQUENCE_PAGE 0x37F

// Opens the vault (when the combination is right): the walker goes to its opening key and the
// trigger is released. With a reward it counts the vault in the episode, adds the reward to
// GameProgress::vaultRewards, records the level's vault opened (LEVEL_FLAG_VAULT), marks the first
// or second vault opened, unlocks the every-vault goal reward when due, starts the opened sequence
// (the Police File's, or else the page's along with a save) and queues the reward's own sequence.
void OpenVault(Vault* self)
{
    s32 sequenceId;
    s32 rewardIndex;
    s32 count;
    s32 options;
    void* rewardSequence;
    BaseObject* sequence;

    // The vault is open; the trigger is no longer heard and the queue is dropped.
    SetStateWalkerTarget(self->stateWalker, VAULT_KEY_OPENING);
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
    // Record the reward, count the vault, and queue the lines for it (retail tests the reward
    // against the mask widened to 64 bits).
    if ((self->reward & (s64)(u32)VAULT_REWARD_ALL) != 0) {
        EpisodeRecord* episode = g_currentEpisode;
        GameProgress* progress = g_saveData;
        LevelRecord* level = g_currentLevel;

        episode->vaultsOpened = episode->vaultsOpened + 1;
        progress->vaultRewards = progress->vaultRewards | self->reward;
        self->world->vault = 0;
        level->flags = level->flags | LEVEL_FLAG_VAULT;

        options = progress->optionFlags;
        if ((options & SAVE_OPTION_FIRST_VAULT_OPENED) == 0) {
            progress->optionFlags = options | SAVE_OPTION_FIRST_VAULT_OPENED;
        } else if ((options & SAVE_OPTION_SECOND_VAULT_OPENED) == 0) {
            progress->optionFlags = options | SAVE_OPTION_SECOND_VAULT_OPENED;
        }

        if (ComputeCompletedGoals() & LEVEL_FLAG_VAULT) {
            UnlockGoalRewards(LEVEL_FLAG_VAULT);
        }

        sequenceId = VAULT_OPENED_SEQUENCE_POLICE_FILE;
        if (self->reward != VAULT_REWARD_POLICE_FILE) {
            sequenceId = VAULT_OPENED_SEQUENCE_PAGE;
            StartMemoryCardSave(&g_memoryCard);
        }

        sequence = (BaseObject*)FindFirstObjectById(self->world, VAULT_OPENED_SEQUENCE_CLASS, sequenceId, self);
        if (sequence != 0) {
            sequence->desc->addToParent(sequence);
        }

        rewardIndex = self->rewardIndex;
        if (rewardIndex >= 0) {
            rewardSequence = self->rewardSequences[rewardIndex];
            if (rewardSequence != 0) {
                count = self->queueCount;
                self->queue[count] = rewardSequence;
                self->queueCount = count + 1;
            }
        }
    }
}

// Rail::maxHeightAbove when the rail has no height limit (FLT_MAX).
#define RAIL_NO_HEIGHT_LIMIT 3.4028235e+38f

// Initialises a rail, with no steering guide and no height limit.
void InitRail(Rail* self)
{
    InitObject(self);
    self->steerGuideId = -1;
    self->maxHeightAbove = RAIL_NO_HEIGHT_LIMIT;
}

// Registers the rail and appends it to the world's rails.
void RegisterRail(Rail* self)
{
    RegisterObject(self);
    AppendToList(&self->world->rails, self);
}

// Unregisters the rail and removes it from the world's rails.
void UnregisterRail(Rail* self)
{
    UnregisterObject(self);
    RemoveFromList(&self->world->rails, self);
}

// The class of a rail's steering guide, a path curve object.
#define RAIL_STEER_GUIDE_CLASS 4

// Starts the rail and looks up its steering guide by id, if it has one.
void StartRail(Rail* self)
{
    StartObject(self);
    if (self->steerGuideId != -1)
        self->steerGuide = (PathCurveObject*)FindFirstObjectById(self->world, RAIL_STEER_GUIDE_CLASS, self->steerGuideId, self);
}

// Copies the rail's data but keeps its own list link.
void CopyRail(Rail* self, Rail* src)
{
    PathCurveObjectLink link;

    link = self->link;
    CopyObjectData(self, src);
    self->link = link;
}

// The gatherer's idle sound (UpdateObjectGatherer) and the sound of its catch (SetObjectGathererState).
#define GATHERER_SOUND_IDLE 0x3B
#define GATHERER_SOUND_CAUGHT 0x3A
// The ids of the objects it draws itself with (LoadObjectGatherer): the low-detail ring below
// GATHERER_HIGH_RING_FIRST_ID, the high-detail ring from it to GATHERER_RING_LAST_ID.
#define GATHERER_RING_FIRST_ID 0x269
#define GATHERER_HIGH_RING_FIRST_ID 0x279
#define GATHERER_RING_LAST_ID 0x287

// The next idle sound: about three seconds from now (RandomGaussian around clock + 3, spread 1,
// limited to 2.5 either side).
static inline f32 NextGathererSoundTime()
{
    return RandomGaussian(g_gameClock.time + 3.0f, 1.0f, 2.5f);
}

// Initialises the collider with idle times 0.5 to 1.0 s, the first idle sound about three seconds
// ahead, and the assist controller's choice of coins to drop.
void InitObjectGatherer(ObjectGatherer* self)
{
    InitCollider(self);
    self->idleTimeMax = 1.0f;
    self->idleTimeMin = 0.5f;
    self->nextSoundTime = NextGathererSoundTime();
    self->coinDropCount = COIN_DROP_ASSISTED;
}

// Loads the collider, joins its member group, resolves its links, and gathers its own ring objects
// (ids GATHERER_RING_FIRST_ID to GATHERER_RING_LAST_ID), started, into the low-detail and the
// high-detail ring.
void LoadObjectGatherer(ObjectGatherer* self, BufferedStream* stream)
{
    s32 id = GATHERER_RING_FIRST_ID;
    LoadCollider(self, stream);
    FindOrBuildMemberGroup(&self->group, self);
    ResolveObjectLinks(self, 1, g_objectGathererLoadLinks);
    for (; id <= GATHERER_RING_LAST_ID; id++) {
        void* ringObject = FindFirstObjectByIdMode1(self->world, id, self);
        if (ringObject != 0) {
            ResolveAndStartObject((BaseObject*)ringObject);
            if (id < GATHERER_HIGH_RING_FIRST_ID) {
                self->lowObjects[self->lowCount++] = ringObject;
            } else {
                self->highObjects[self->highCount++] = ringObject;
            }
        }
    }
}

// Resolves its links and starts the placed object, then starts wandering, its ring counted from here.
void StartObjectGatherer(ObjectGatherer* self)
{
    ResolveObjectLinks(self, 1, g_objectGathererStartLinks);
    StartPlacedObject(self);
    self->state = GATHERER_STATE_NONE;
    SetObjectGathererState(self, GATHERER_STATE_WANDER);
    self->ringAdvancePos = self->worldPos;
}

// Registers the collider and appends it to the world's gatherers.
void AddObjectGatherer(ObjectGatherer* self)
{
    RegisterCollider(self);
    AppendToList(&self->world->objectGatherers, self);
}

// Unregisters the collider and removes it from the world's gatherers.
void RemoveObjectGatherer(ObjectGatherer* self)
{
    UnregisterCollider(self);
    RemoveFromList(&self->world->objectGatherers, self);
}

// Copies the collider but keeps this gatherer's own 64-bit value at 0x600 (q600).
void CopyObjectGatherer(ObjectGatherer* self, ObjectGatherer* src)
{
    PackedS64 kept;
    kept = self->q600;
    CopyCollider(self, src);
    self->q600 = kept;
}

// A hiding place a gatherer can flee to (a gather target, ChooseObjectGathererCandidate): a point
// in the frame of an object.
struct GatherCandidate {
    u8 pad00[0x18];
    void* frame;            // 0x18: the object whose frame pos is in
    u8 pad1C[0x40 - 0x1C];
    Vec4 pos;              // 0x40
};

// Where the gatherer's hiding place is in the world now.
static inline void GetGathererHidingPoint(ObjectGatherer* self, Vec4* out)
{
    GatherCandidate* place = (GatherCandidate*)self->candidate;
    TransformPointBetweenFrames((PlacedObject*)place->frame, 0, &place->pos, out);
}

// Physics step of the gatherer: after the collider step it turns, in the horizontal plane, toward
// its wander point (wandering) or its hiding place (fleeing), and otherwise steers its rotation
// toward zero.
void StepObjectGatherer(ObjectGatherer* self, f32 dt)
{
    Vec4 toGoal;
    Mat3 basis;
    Vec4 goal;
    StepCollider(self, dt);
    switch (self->state) {
    // The two turns stay separate: one shared tail through a goal pointer compiles differently.
    case GATHERER_STATE_WANDER:
        Vu0::Q(toGoal) = Vu0::Sub(Vu0::Q(self->wanderPoint), Vu0::Q(self->worldPos));
        toGoal.z = 0.0f;
        BuildBasisFromX(&toGoal, &basis);
        TurnColliderTowardRotation(self, dt, &basis, g_gathererTurnRamp);
        break;
    case GATHERER_STATE_FLEE:
        GetGathererHidingPoint(self, &goal);
        Vu0::Q(toGoal) = Vu0::Sub(Vu0::Q(goal), Vu0::Q(self->worldPos));
        toGoal.z = 0.0f;
        BuildBasisFromX(&toGoal, &basis);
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

// How near the active collider (half a second ahead) scares an idle or wandering gatherer, and
// how far it must be before a hidden one comes out.
#define GATHERER_SCARE_RADIUS 300.0f
#define GATHERER_SAFE_RADIUS 600.0f

// The squared distance between two points.
static inline f32 GathererDistanceSquared(Vec4& a, Vec4& b)
{
    return Vu0::ToFloatMoved(Vu0::Dot(Vu0::Sub(Vu0::Q(a), Vu0::Q(b)), Vu0::Sub(Vu0::Q(a), Vu0::Q(b))));
}

// Slot 17 of the gatherer, each frame: its idle sound, its state's transitions (it and its
// neighbours flee to a hiding place once the active collider comes within GATHERER_SCARE_RADIUS),
// and its speed.
void UpdateObjectGatherer(ObjectGatherer* self, f32 dt)
{
    Vec4 dir;
    Vec4 threatPos;
    SwitchedCollider* threat = (SwitchedCollider*)GetActiveSwitchedCollider();
    UpdateCollider(self, dt);
    s32 state = self->state;
    // Where the active collider will be in half a second.
    if (threat != 0) {
        u128 pos = Vu0::Q(threat->worldPos);
        Vu0::Q(threatPos) = Vu0::MulAddX(pos, Vu0::Q(threat->velocity), Vu0::Scalar(0.5f));
    }
    // The idle sound, every three seconds or so while not caught or hidden.
    if (state < GATHERER_STATE_CAUGHT) {
        if (state >= GATHERER_STATE_IDLE && self->nextSoundTime < g_gameClock.time) {
            StartSoundEffect(GATHERER_SOUND_IDLE, 0, self, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            self->nextSoundTime = NextGathererSoundTime();
        }
    }
    // The collider comes near an idle or wandering gatherer: it and those near it flee.
    if (threat != 0 && (u32)state <= GATHERER_STATE_WANDER && GathererDistanceSquared(threatPos, self->worldPos) < GATHERER_SCARE_RADIUS * GATHERER_SCARE_RADIUS) {
        ListFrame frame;
        BeginListWalk::Of(&frame, &self->world->objectGatherers);
        ObjectGatherer* other;
        while ((other = NextInList<ObjectGatherer>::Of(&frame)) != 0) {
            if (self != other) {
                s32 near = GathererDistanceSquared(other->worldPos, self->worldPos) < self->neighborRadius * self->neighborRadius;
                if (near) {
                    SetObjectGathererState(other, GATHERER_STATE_FLEE);
                }
            }
        }
        state = GATHERER_STATE_FLEE;
        g_activeListFrames = frame.prev;
    } else {
        s32 side;
        s32 stuck;
        switch (state) {
        // Idle: wander once the time is up.
        case GATHERER_STATE_IDLE:
            if (self->modeEndTime < g_gameClock.time) {
                state = GATHERER_STATE_WANDER;
            }
            break;
        // Wandering: hop forward when stuck on the ground; rest when the time is up or the point is
        // reached (within 20 horizontally).
        case GATHERER_STATE_WANDER: {
            stuck = 0;
            if (self->ring == 0 && self->modeStartTime + 0.5f < g_gameClock.time && Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->velocity))) < self->state1Speed * 0.1f) {
                stuck = FindColliderFloorContact(self, 0, &side) != 0;
            }
            if (stuck) {
                Vec4 hop;
                Vu0::Q(hop) = Vu0::MulXSum(Vu0::Q(self->worldRot.r[0]), Vu0::Scalar(self->state1Speed * 0.7f), Vu0::Q(g_unitZVector), Vu0::ScalarAt(self->upwardPush));
                self->desc02()->setVelocity(self, &hop);
                break;
            }
            if (self->modeEndTime < g_gameClock.time) {
                state = GATHERER_STATE_IDLE;
                break;
            }
            if (Vu0::ToFloatMoved(Vu0::DotXY(Vu0::Sub(Vu0::Q(self->wanderPoint), Vu0::Q(self->worldPos)), Vu0::Sub(Vu0::Q(self->wanderPoint), Vu0::Q(self->worldPos)))) < 20.0f * 20.0f) {
                state = GATHERER_STATE_IDLE;
            }
            break;
        }
        // Fleeing: hop when stuck; wander again when the time is up; hide once inside the place.
        case GATHERER_STATE_FLEE: {
            stuck = 0;
            if (self->ring == 0 && self->modeStartTime + 0.7f < g_gameClock.time && Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->velocity))) < self->state2Speed * 0.3f) {
                stuck = FindColliderFloorContact(self, 0, &side) != 0;
            }
            if (stuck) {
                Vec4 hop;
                Vu0::Q(hop) = Vu0::MulXSum(Vu0::Q(self->worldRot.r[0]), Vu0::Scalar(self->state2Speed * 0.5f), Vu0::Q(g_unitZVector), Vu0::ScalarAt(self->upwardPush));
                self->desc02()->setVelocity(self, &hop);
                break;
            }
            if (self->modeEndTime < g_gameClock.time) {
                state = GATHERER_STATE_WANDER;
                break;
            }
            if (self->candidate != 0 && TestPointAgainstObjectShape((ObjectGatherer*)self->candidate, &self->worldPos) != 0) {
                state = GATHERER_STATE_HIDDEN;
            }
            break;
        }
        case GATHERER_STATE_CAUGHT:
            break;
        // Hidden: come out and wander after the time once the collider is farther than
        // GATHERER_SAFE_RADIUS (the walk over the gatherers tests this gatherer's own distance,
        // under the scare radius, which then always fails); else stay still.
        case GATHERER_STATE_HIDDEN:
            if (self->modeEndTime < g_gameClock.time && threat != 0 && GATHERER_SAFE_RADIUS * GATHERER_SAFE_RADIUS < GathererDistanceSquared(self->worldPos, threat->worldPos)) {
                ListFrame frame;
                s32 anyScared = 0;
                BeginListWalk::Of(&frame, &self->world->objectGatherers);
                while (NextInList<ObjectGatherer>::Of(&frame) != 0) {
                    if (GathererDistanceSquared(self->worldPos, threat->worldPos) < GATHERER_SCARE_RADIUS * GATHERER_SCARE_RADIUS) {
                        anyScared = 1;
                        break;
                    }
                }
                if (anyScared != 0) {
                    self->modeEndTime = g_gameClock.time + RandomFloatInRange(0.2f, 3.0f);
                } else {
                    state = GATHERER_STATE_WANDER;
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
    // Wandering and fleeing run toward their point, slower near the hiding place (within 500, the
    // quadratic g_gathererApproachCurve) and while still turned away from it.
    switch (state) {
    case GATHERER_STATE_WANDER:
    case GATHERER_STATE_FLEE: {
        f32 speed;
        if (state == GATHERER_STATE_WANDER) {
            Vu0::Q(self->heading) = Vu0::Sub(Vu0::Q(self->wanderPoint), Vu0::Q(self->worldPos));
            speed = self->state1Speed;
        } else {
            speed = self->state2Speed;
            Vec4 hidingPoint;
            GetGathererHidingPoint(self, &hidingPoint);
            u128 toPlace = Vu0::Sub(Vu0::Q(hidingPoint), Vu0::Q(self->worldPos));
            f32 dist = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(toPlace, toPlace)));
            if (dist < 500.0f) {
                speed = self->state2Speed <? (g_gathererApproachCurve[0] + dist * (g_gathererApproachCurve[1] + dist * g_gathererApproachCurve[2]));
            }
            Vu0::Q(self->heading) = toPlace;
        }
        // Full speed facing the heading, none facing away or sideways.
        dir = self->heading;
        Vu0::Q(dir) = Vu0::DivX(Vu0::Q(dir), Vu0::Length(Vu0::Q(dir)));
        f32 facing = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(self->worldRot.r[0]), Vu0::Q(dir)));
        // Bounds held in locals: written as literals the comparison compiles differently.
        f32 lo = 0.0f;
        f32 hi = 1.0f;
        if (facing < lo) {
            facing = lo;
        } else if (hi < facing) {
            facing = hi;
        }
        self->currentSpeed = facing * speed;
        ClearRootTries(self);
        return;
    }
    case GATHERER_STATE_IDLE:
    case GATHERER_STATE_CAUGHT:
    case GATHERER_STATE_HIDDEN:
        self->currentSpeed = 0.0f;
        return;
    }
}

ASM_FUNC(func_0019BB10);

ASM_FUNC(func_0019BB90);

// Object flag bit 32: the object is not drawn [inference: the draw slots that test it return].
#define OBJECT_FLAG_HIDE_DRAW 0x100000000ULL

// Draw slot of the gatherer: draws it with the object that matches its state: its own LOD object
// while idle, the low-detail ring while wandering and the high-detail ring while fleeing (the ring
// advancing to its next object each time the gatherer has moved farther than the state's ring step
// since the last change: its run cycle); nothing while hidden or when flag bit 32 is set.
void ApplyObjectGathererLodObject(ObjectGatherer* self, void* cam, void* xf)
{
    Vec4 transform[4];
    ListFrame frame;
    PlacedObject* obj;
    if (self->state == GATHERER_STATE_HIDDEN) {
        return;
    }
    if (self->flags & OBJECT_FLAG_HIDE_DRAW) {
        return;
    }
    BuildPlacedObjectTransform(self, (Quad16*)xf, (ScaledTransform*)transform);
    switch (self->state) {
    case GATHERER_STATE_IDLE:
        obj = (PlacedObject*)self->lodObject;
        obj->desc02()->applyTransform(obj, cam, transform);
        break;
    // The ring step is written out in each case: a shared inline helper (returning the object, or
    // only advancing the ring) compiles differently.
    case GATHERER_STATE_WANDER: {
        f32 stepSquared = self->ringStepInStateOne * self->ringStepInStateOne;
        u128 moved = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(self->ringAdvancePos));
        s32 far = stepSquared < Vu0::ToFloatMoved(Vu0::Dot(moved, moved));
        if (far) {
            self->ring = (self->ring + 1) % self->lowCount;
            Vu0::Q(self->ringAdvancePos) = Vu0::Q(self->worldPos);
        }
        obj = (PlacedObject*)self->lowObjects[self->ring];
        obj->desc02()->applyTransform(obj, cam, transform);
        break;
    }
    case GATHERER_STATE_FLEE: {
        f32 stepSquared = self->ringStepInStateTwo * self->ringStepInStateTwo;
        u128 moved = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(self->ringAdvancePos));
        s32 far = stepSquared < Vu0::ToFloatMoved(Vu0::Dot(moved, moved));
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

// Object event slot of the gatherer (it is hit): the first time, it is caught and sends kind 6,
// with the event's position and velocity, to its group's object; always returns 1 (handled).
s32 HandleObjectGathererObjectEvent(ObjectGatherer* self, ObjectEvent* event)
{
    SlotMessage message;
    if (self->state != GATHERER_STATE_CAUGHT) {
        SetObjectGathererState(self, GATHERER_STATE_CAUGHT);
        BaseObject* groupObject = (BaseObject*)self->group;
        if (groupObject != 0) {
            message.kind = 6;
            message.vb = event->pos;
            message.va = event->velocity;
            groupObject->desc->receiveMessage(groupObject, &message);
        }
    }
    return 1;
}

// Picks the hiding place to flee to: of the world's gather targets within neighborRadius, the one
// whose segment from the gatherer passes farthest from the active collider (among those that
// start right at it, the nearest), kept in candidate.
void ChooseObjectGathererCandidate(ObjectGatherer* self)
{
    ListFrame frame;
    Vec4 point;
    f32 along;
    f32 dist;
    f32 bestDist;
    f32 bestAlong;
    f32 bestLen;
    GatherCandidate* best;
    if (GetActiveSwitchedCollider() == 0) {
        return;
    }
    best = 0;
    bestDist = 0.0f;
    BeginListWalk::Of(&frame, &self->world->gatherTargets);
    GatherCandidate* place;
    while ((place = NextInList<GatherCandidate>::Of(&frame)) != 0) {
        TransformPointBetweenFrames((PlacedObject*)place->frame, 0, &place->pos, &point);
        f32 reach = self->neighborRadius;
        f32 reachSquared = reach * reach;
        u128 offset = Vu0::Sub(Vu0::Q(point), Vu0::Q(self->worldPos));
        s32 far = reachSquared < Vu0::ToFloatMoved(Vu0::Dot(offset, offset));
        if (!far) {
            // How far the collider is from the segment gatherer -> place, and where along it.
            MeasurePointToSegment(&((PlacedObject*)GetActiveSwitchedCollider())->worldPos, &self->worldPos, &point, &along, &dist);
            f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(point), Vu0::Q(self->worldPos))));
            if (bestDist < dist || (along < 0.0001f && bestAlong < 0.0001f && len < bestLen)) {
                bestAlong = along;
                bestDist = dist;
                best = place;
                bestLen = len;
            }
        }
    }
    self->candidate = best;
    g_activeListFrames = frame.prev;
}

// Hides the gatherer in its hiding place (suspend non-zero: it leaves the world's gatherers and its
// companion object is turned off) or brings it out (it rejoins the list, its companion is turned on
// and it is placed clear of contacts at the hiding place). Its collider and all its parts are
// listed or not to match, and its velocities zeroed.
void SetObjectGathererSuspended(ObjectGatherer* self, s32 suspend)
{
    if (suspend != 0) {
        RemoveFromList(&self->world->objectGatherers, self);
        ((BaseObject*)self->companionObject)->desc->removeFromParent((BaseObject*)self->companionObject);
    } else {
        Quad4 hidingPoint;
        AppendToList(&self->world->objectGatherers, self);
        ((BaseObject*)self->companionObject)->desc->addToParent((BaseObject*)self->companionObject);
        GetGathererHidingPoint(self, (Vec4*)&hidingPoint);
        PlaceColliderClearOfContacts((Collider*)self, (Vec4*)&hidingPoint, (Vec4*)&g_unitZVector);
    }
    SetColliderPartListed(self, suspend == 0);
    ListWalker parts(&self->parts);
    s32 part = parts.Next();
    while (part != 0) {
        SetColliderPartListed((ObjectGatherer*)part, suspend == 0);
        part = parts.Next();
    }
    self->desc02()->setVelocity(self, (Vec4*)&g_zeroVector);
    self->desc02()->setSpin(self, (Vec4*)&g_zeroVector);
}

// Switches the gatherer to a new state (nothing if unchanged): leaving the hiding place brings it
// out; idle lasts a random time between idleTimeMin and idleTimeMax, wandering heads for a random
// point within wanderRadius for 3 to 5 s, fleeing heads for a chosen hiding place for up to 10 s,
// caught plays its sound and drops its coins (DropRewardPickups) before it leaves the world, and
// hidden suspends it for 3 to 15 s.
void SetObjectGathererState(ObjectGatherer* self, s32 state)
{
    Vec4 offset;
    if (self->state == state) {
        return;
    }
    if (self->state == GATHERER_STATE_HIDDEN) {
        SetObjectGathererSuspended(self, 0);
        self->candidate = 0;
    }
    ((PlacedObject*)self->companionObject)->visibilityMask = 14;
    self->modeEndTime = g_gameClock.time;
    switch (state) {
    case GATHERER_STATE_IDLE:
        self->modeEndTime = self->modeEndTime + RandomFloatInRange(self->idleTimeMin, self->idleTimeMax);
        self->ring = 0;
        Vu0::Q(self->ringAdvancePos) = Vu0::Q(self->worldPos);
        break;
    case GATHERER_STATE_WANDER: {
        f32 angle = RandomFloatInRange(0.0f, 6.2831855f);
        f32 radius = RandomFloatInRange(0.0f, self->wanderRadius);
        ComputePolarOffset((Vec3*)&offset, angle, radius, 0.0f);
        Vu0::Q(self->wanderPoint) = Vu0::Add(Vu0::Q(self->initialPos), Vu0::Q(offset));
        self->ring = 0;
        self->modeEndTime = self->modeEndTime + RandomFloatInRange(3.0f, 5.0f);
        break;
    }
    case GATHERER_STATE_FLEE:
        ChooseObjectGathererCandidate(self);
        self->modeEndTime = self->modeEndTime + 10.0f;
        self->ring = 0;
        break;
    case GATHERER_STATE_CAUGHT:
        StartSoundEffect(GATHERER_SOUND_CAUGHT, 0, 0, &self->worldPos, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        DropRewardPickups(&g_assistController, &self->worldPos, self->coinDropCount, self->coinDropKeepsCountdowns);
        self->desc->removeFromParent(self);
        break;
    case GATHERER_STATE_HIDDEN:
        SetObjectGathererSuspended(self, 1);
        self->modeEndTime = self->modeEndTime + RandomFloatInRange(3.0f, 15.0f);
        break;
    }
    self->state = state;
    self->modeStartTime = g_gameClock.time;
}

// Registers the hiding place and appends it to the world's gather targets.
void RegisterGatherTarget(BaseObject* self)
{
    RegisterObject(self);
    AppendToList(&self->world->gatherTargets, self);
}

// Unregisters the hiding place and removes it from the world's gather targets.
void UnregisterGatherTarget(BaseObject* self)
{
    UnregisterObject(self);
    RemoveFromList(&self->world->gatherTargets, self);
}

// Initialises the object with both ids at 0x34 and 0x38 unset (-1).
void InitAimBlendGrid(AimBlendGrid* obj)
{
    InitObject(obj);
    obj->sampledObjectId = -1;
    obj->rootObjectId = -1;
}

// Slot 10 of the aim blend grid (class 0x8B).
// Loads an aim blend grid from the stream: the 24 slot ids, the resolution, the mesh, the per-point
// records (computing each one's 24 blend weights from its grid coordinates), the cells (four
// corner indices each), and the plane tree of nodes with its child links (a positive number n is
// node n-1, a negative one ~n the leaf cell n, 0 none), then a float and the property records.
void LoadAimBlendGrid(AimBlendGrid* self, LoadStream* stream)
{
    BufferedStream* in = (BufferedStream*)stream;
    for (s32 slot = 0; slot < AIM_BLEND_SLOT_COUNT; slot++) {
        self->slots[slot].id = ReadBufferedS16(in);
    }
    // The mesh, and each point's blend weights from its place in the grid.
    self->resolution = ReadBufferedS16(in);
    ReadMeshFromStream(in, &self->mesh);
    self->pointRecords = (GridRecord*)AllocateZeroedFrontMemory(self->mesh.vertCount * sizeof(GridRecord));
    for (s32 point = 0; point < self->mesh.vertCount; point++) {
        f32 x;
        f32 y;
        f32 z;
        GridRecord* record = &self->pointRecords[point];
        self->pointRecords[point].id = ReadBufferedS8(in);
        DecodeAimBlendGridIndex(self, point, &x, &y, &z);
        ComputeGridBlendWeights(self, (f32*)record->pos, x, y, z);
    }
    // The cells: four corner indices each.
    self->cellCount = ReadBufferedS16(in);
    self->cells = (u8*)AllocateZeroedFrontMemory(self->cellCount * sizeof(GridCell));
    for (s32 cell = 0; cell < self->cellCount; cell++) {
        s32* corner = ((GridCell*)self->cells)[cell].corner;
        for (s32 j = 0; j < 4; j++) {
            corner[j] = ReadBufferedS16(in);
        }
    }
    // The plane tree: each node's plane face and its two children.
    self->nodeCount = self->fD4 = ReadBufferedS16(in);
    self->nodes = (AimPlaneNode*)AllocateZeroedFrontMemory(self->nodeCount * sizeof(AimPlaneNode));
    self->leaves = (AimPlaneEdge*)AllocateZeroedFrontMemory(self->nodeCount * sizeof(AimPlaneEdge));
    for (s32 n = 0; n < self->nodeCount; n++) {
        AimPlaneNode* node = &self->nodes[n];
        AimPlaneEdge* leaf = &self->leaves[n];
        s32 face = ReadBufferedS16(in);
        s32 behind = ReadBufferedS16(in);
        s32 front = ReadBufferedS16(in);
        node->a = (u8*)self->mesh.faces + (face << 5);
        if (behind > 0) {
            behind--;
            node->b = (u8*)&self->nodes[behind];
        } else if (behind < 0) {
            behind = ~behind;
            leaf->a = self->cells + (behind << 4);
        }
        if (front > 0) {
            front--;
            node->c = (u8*)&self->nodes[front];
        } else if (front < 0) {
            front = ~front;
            leaf->b = self->cells + (front << 4);
        }
    }
    self->fE0 = ReadBufferedFloat(in);
    ReadPropertyRecords(self, stream);
}

// Slot 16 of the aim blend grid.
// Starts the grid: finds its root and sampled objects and the 24 slot objects, builds the combined
// blend animation from them and samples it at the grid's blend point (and at a second point if
// there is a second vector, otherwise both are the same), keeping the sample time and the two
// resulting points.
void StartAimBlendGrid(AimBlendGrid* self)
{
    s32 i;
    StartObject(self);
    self->rootObject = FindFirstObjectByIdMode4(self->world, self->rootObjectId, self);
    if (self->rootObject == 0) return;
    self->sampledObject = FindFirstObjectByIdMode1(self->world, self->sampledObjectId, self->rootObject);
    if (self->sampledObject == 0) return;
    // Combine the 24 slot animations into one blend.
    for (i = 0; i < AIM_BLEND_SLOT_COUNT; i++) {
        GridBlendSlot* blendSlot = &self->slots[i];
        SlotObject* slotObject = (SlotObject*)FindFirstObjectByIdMode1(self->world, blendSlot->id, self->rootObject);
        blendSlot->object = slotObject;
        if (slotObject != 0) slotObject->vtbl[7](slotObject);
    }
    ComputeWrappedDeltas(0x20, AIM_BLEND_SLOT_COUNT, (u8*)self->slots, 0x10, 2, D_0026ABD0);
    BuildCombinedBlendAnimation((Collider*)self->rootObject, 0x20, AIM_BLEND_SLOT_COUNT, (u8*)self->slots, 1, D_0026ABE0, D_0026ABD8, (RuntimeAnimation**)&self->blendAnimation);
    if (self->blendAnimation->key == 0) self->blendAnimation->key = 1;
    void* flaggedObject = FindFirstObjectByIdMode1(self->world, 0x36, self->rootObject);
    if (flaggedObject != 0) SetBlendEntryRecordFlag(self->blendAnimation, flaggedObject);
    // Sample the blend at the grid's own point, and at its second point when it has one.
    // Written out twice: a shared inline sampling helper compiles differently.
    f32 weights[AIM_BLEND_SLOT_COUNT];
    ComputeGridBlendWeights(self, weights, self->blendX, self->blendY, self->blendZ);
    GridBlendSlot* slot = self->slots;
    f32* weight = weights;
    for (i = 0; i < AIM_BLEND_SLOT_COUNT; i++, slot++) *(f32*)slot = *weight++;
    SetBlendItemWeights(self->blendAnimation, 0x20, AIM_BLEND_SLOT_COUNT, self->slots);
    SampleAnimationFrameChain(self->blendAnimation, self->blendAnimation->sequences->pairs[1].a, 0.0f, (PlacedObject*)self->sampledObject, (PlacedObject*)self->rootObject, 1,
                  (Vec4*)&self->blendPoint, 0, 0, 0);
    self->sampleTime = self->blendAnimation->sequences->pairs[1].a;
    if (self->hasSecondVector != 0) {
        ComputeGridBlendWeights(self, weights, self->secondBlendX, self->secondBlendY, self->secondBlendZ);
        slot = self->slots;
        weight = weights;
        for (i = 0; i < AIM_BLEND_SLOT_COUNT; i++, slot++) *(f32*)slot = *weight++;
        SetBlendItemWeights(self->blendAnimation, 0x20, AIM_BLEND_SLOT_COUNT, self->slots);
        SampleAnimationFrameChain(self->blendAnimation, self->blendAnimation->sequences->pairs[1].a, 0.0f, (PlacedObject*)self->sampledObject, (PlacedObject*)self->rootObject, 1,
                      (Vec4*)&self->originPoint, 0, 0, 0);
    } else {
        self->originPoint = self->blendPoint;
    }
    self->f50 = 1;
}

// Blends the pose of an aim point inside a grid cell (a tetrahedron of four grid points): each
// corner's weight is the point's barycentric coordinate, its distance from the face opposite the
// corner as a share of the corner's own; the corners' 24 slot weights summed by those weights go
// to the grid's slots and on to the blend animation.
void BlendCellCornerRecords(AimBlendGrid* self, GridCell* cell, Quad16* point)
{
    s32 face[3];
    Vec4 side1;
    Vec4 side2;
    Vec4 normal;
    f32 weight[4];
    s32 i;
    s32 j;
    s32 slot;
    // Each corner's weight: how far the point is from the face opposite it, as a share of the
    // corner's own distance.
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 3; j++) {
            face[j] = cell->corner[(i + j + 1) % 4];
        }
        Vec4* gridPoints = (Vec4*)self->mesh.verts;
        Vu0::Q(side1) = Vu0::Sub(Vu0::Q(gridPoints[face[1]]), Vu0::Q(gridPoints[face[0]]));
        Vu0::Q(side2) = Vu0::Sub(Vu0::Q(gridPoints[face[2]]), Vu0::Q(gridPoints[face[0]]));
        Vu0::Q(normal) = Vu0::Cross(Vu0::Q(side1), Vu0::Q(side2));
        Vu0::Q(normal) = Vu0::DivX(Vu0::Q(normal), Vu0::Length(Vu0::Q(normal)));
        f32 pointDist = Vu0::ToFloat(Vu0::Dot(Vu0::Q(*point), Vu0::Q(normal)));
        f32 faceDist = Vu0::ToFloat(Vu0::Dot(Vu0::Q(gridPoints[face[0]]), Vu0::Q(normal)));
        f32 cornerDist = Vu0::ToFloat(Vu0::Dot(Vu0::Q(gridPoints[cell->corner[i]]), Vu0::Q(normal)));
        weight[i] = (pointDist - faceDist) / (cornerDist - faceDist);
    }
    // Sum the corners' records by those weights into each slot's weight, its first word (out[slot * 8]
    // steps over the 0x20-byte slots; writing through &self->slots[slot] compiles differently).
    for (slot = 0; slot < AIM_BLEND_SLOT_COUNT; slot++) {
        f32* out = (f32*)self->slots;
        out[slot * 8] = 0.0f;
    }
    for (i = 0; i < 4; i++) {
        f32 w = weight[i];
        f32* record = (f32*)self->pointRecords[cell->corner[i]].pos;
        for (slot = 0; slot < AIM_BLEND_SLOT_COUNT; slot++) {
            f32* out = (f32*)self->slots;
            out[slot * 8] += record[slot] * w;
        }
    }
    SetBlendItemWeights(self->blendAnimation, 0x20, AIM_BLEND_SLOT_COUNT, self->slots);
}

// Computes the 24 blend weights for a grid coordinate (x in -1 to 1, left to right; y in 0 to 1,
// low to high; z in 0 to 3, the four levels): the products of the weights along each axis, linear
// between neighbouring grid lines, written in the order of the slots.
void ComputeGridBlendWeights(AimBlendGrid* self, f32* out, f32 x, f32 y, f32 z)
{
    f32 xLeft, xMid;
    f32 level2, level3, level0;
    f32 yLow = 1.0f - y;
    // From here x is the weight of the right side (x > 0) and z that of level 1.
    if (x < 0.0f) {
        xMid = x + 1.0f;
        xLeft = -x;
        x = 0.0f;
    } else {
        xMid = 1.0f - x;
        xLeft = 0.0f;
    }
    if (z < 1.0f) {
        level0 = 1.0f - z;
        level3 = 0.0f;
        level2 = 0.0f;
    } else if (z < 2.0f) {
        z = 2.0f - z;
        level3 = 0.0f;
        level2 = 1.0f - z;
        level0 = 0.0f;
    } else {
        level2 = 3.0f - z;
        z = 0.0f;
        level3 = 1.0f - level2;
        level0 = 0.0f;
    }
    // Slot i = 8 * xSide + 4 * ySide + level. The 24 weights in retail's order: every xLeft and xMid
    // product but out[7] and out[15] first, then the xRight (x) products with out[7] and out[15] among them. sched1 orders these products by
    // register weight, then by source order (docs/toolchain/sched1.md, "Thirty-two products of
    // equal priority"), and only this order gives retail's registers.
    out[0] = level0 * yLow * xLeft;
    out[4] = level0 * y * xLeft;
    out[8] = level0 * yLow * xMid;
    out[1] = z * yLow * xLeft;
    out[5] = z * y * xLeft;
    out[12] = level0 * y * xMid;
    out[9] = z * yLow * xMid;
    out[13] = z * y * xMid;
    out[2] = level2 * yLow * xLeft;
    out[6] = level2 * y * xLeft;
    out[3] = level3 * yLow * xLeft;
    out[10] = level2 * yLow * xMid;
    out[14] = level2 * y * xMid;
    out[11] = level3 * yLow * xMid;
    out[16] = level0 * yLow * x;
    out[20] = level0 * y * x;
    out[17] = z * yLow * x;
    out[21] = z * y * x;
    out[7] = level3 * y * xLeft;
    out[15] = level3 * y * xMid;
    out[18] = level2 * yLow * x;
    out[22] = level2 * y * x;
    out[19] = level3 * yLow * x;
    out[23] = level3 * y * x;
}

// Turns a grid point's index back into its grid coordinate: with resolution n the grid has 2n+1
// columns in x by n+1 in y by 3n+1 in z, numbered z fastest; the x column is counted from -n, so
// the coordinate is x in -1 to 1, y in 0 to 1 and z in 0 to 3 (ComputeGridBlendWeights).
void DecodeAimBlendGridIndex(AimBlendGrid* self, s32 index, f32* x, f32* y, f32* z)
{
    s32 n = self->resolution;
    s32 column = index / ((n + 1) * (3 * n + 1));
    s32 inColumn = index - column * (n + 1) * (3 * n + 1);
    s32 row = inColumn / (3 * n + 1);
    s32 level = inColumn - row * (3 * n + 1);
    *x = (f32)(column - n) / (f32)self->resolution;
    *y = (f32)row / (f32)self->resolution;
    *z = (f32)level / (f32)self->resolution;
}

// Sets the grid coordinate StartAimBlendGrid samples the blend at first.
void SetAimBlendGridVector(AimBlendGrid* self, f32 x, f32 y, f32 z)
{
    self->blendX = x;
    self->blendY = y;
    self->blendZ = z;
}

// Sets the same grid coordinate and marks hasSecondVector (it writes blendX..Z all the same, not
// secondBlendX..Z).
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
void PlaceFramePointAtTime(AimBlendGrid* self, FramePoint* target, Vec4* out, f32 t)
{
    Vec4 pos;
    Mat3 rot;
    ComputeObjectFrameAtTime((PlacedObject*)target->object, 0, t, &pos, &rot, 0, 0);
    Vu0::Q(*out) = Vu0::Add(Vu0::Rotate(rot, Vu0::Q(target->point)), Vu0::Q(pos));
}

// The point PlaceFramePointAtTime places at time t, in the frame of the aim blend grid's root
// object at that time.
void PlaceFramePointInOwnerFrame(AimBlendGrid* self, FramePoint* target, Vec4* out, f32 t)
{
    Vec4 rootPos;
    Vec4 point;
    Mat3 rootRot;
    PlaceFramePointAtTime(self, target, &point, t);
    ComputeObjectFrameAtTime((PlacedObject*)self->rootObject, 0, t, &rootPos, &rootRot, 0, 0);
    Vu0::Q(point) = Vu0::Sub(Vu0::Q(point), Vu0::Q(rootPos));
    Vu0::Q(*out) = Vu0::RotateTransposed(rootRot, Vu0::Q(point));
}

// The plane of a tree node (a mesh face): points with dot(p, normal) = dist lie on it.
struct TreePlane {
    Vec4 normal;
    f32 dist;
};

// Below this distance from a node's plane a point counts as on it.
#define AIM_PLANE_EPSILON 0.0001f

// Walks the plane tree from node (the root if null) to the leaf cell that holds point: it goes to
// the child on the side of the node's plane the point is on (behind: b, in front: c); a point on
// the plane tries the front first, then the back. Gives the cell found, or 0 when the side it
// ends on has no cell (outside the grid).
u8* FindPlaneTreeLeafAtPoint(AimBlendGrid* self, AimPlaneNode* node, Vec4* point)
{
    if (node == 0) {
        node = self->nodes;
    }
    for (;;) {
        TreePlane* plane = (TreePlane*)node->a;
        f32 d = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(*point), Vu0::Q(plane->normal))) - plane->dist;
        if (d < -AIM_PLANE_EPSILON) {
            if (node->b == 0) {
                return self->leaves[node - self->nodes].a;
            }
            node = (AimPlaneNode*)node->b;
        } else if (d > AIM_PLANE_EPSILON) {
            if (node->c == 0) {
                return self->leaves[node - self->nodes].b;
            }
            node = (AimPlaneNode*)node->c;
        } else {
            // On the plane: the front first, then the back.
            u8* cell;
            if (node->c == 0) {
                cell = self->leaves[node - self->nodes].b;
            } else {
                cell = FindPlaneTreeLeafAtPoint(self, (AimPlaneNode*)node->c, point);
            }
            if (cell != 0) {
                return cell;
            }
            if (node->b == 0) {
                return self->leaves[node - self->nodes].a;
            }
            node = (AimPlaneNode*)node->b;
        }
    }
}

// Limits an aim point to the grid: a point inside a cell is kept; otherwise it bisects the segment
// from the grid's origin point (inside) to it, ten halvings, for the farthest point still inside,
// falling back on the blend point. The point, its cell and its distance from target go into the
// outputs that are not 0.
void FindNearestAcceptedPointOnSegment(AimBlendGrid* self, Vec4* target, Vec4* out, GridCell** cellOut, f32* distOut)
{
    Vec4 point;
    Vec4 best;
    // A point already inside the grid is its own answer.
    GridCell* targetCell = (GridCell*)FindPlaneTreeLeafAtPoint(self, 0, target);
    GridCell* found;
    if (targetCell != 0) {
        if (out != 0) {
            *out = *target;
        }
        if (cellOut != 0) {
            *cellOut = targetCell;
        }
        if (distOut != 0) {
            *distOut = 0.0f;
        }
        return;
    }
    // Otherwise halve the segment ten times, keeping the inside part toward the origin.
    found = 0;
    f32 inside = 0.0f;
    f32 outside = 1.0f;
    for (s32 i = 0; i < 10; i++) {
        f32 t = (inside + outside) * 0.5f;
        Vu0::Q(point) = Vu0::MulXSum(Vu0::Q(*(Vec4*)&self->originPoint), Vu0::Scalar(1.0f - t), Vu0::Q(*target), Vu0::Scalar(t));
        GridCell* cell = (GridCell*)FindPlaneTreeLeafAtPoint(self, 0, &point);
        if (cell != 0) {
            found = cell;
            inside = t;
            best = point;
        } else {
            outside = t;
        }
    }
    if (found == 0) {
        best = *(Vec4*)&self->blendPoint;
        found = (GridCell*)FindPlaneTreeLeafAtPoint(self, 0, &best);
    }
    if (out != 0) {
        *out = best;
    }
    if (cellOut != 0) {
        *cellOut = found;
    }
    if (distOut != 0) {
        Vu0::StoreX(*distOut, Vu0::Length(Vu0::Sub(Vu0::Q(*target), Vu0::Q(best))));
    }
}

// Aims at a target object: its point placed at the time left of the cane move (at least one
// frame), in the grid root's frame, limited to the grid, and the cell's corner poses blended there.
void TrackAimTargetObject(Player* self, AimBlendGrid* grid, void* target)
{
    Quad16 targetPoint;
    Quad16 aimPoint;
    GridCell* cell;
    f32 dist;
    if (target != 0) {
        f32 timeLeft = self->caneModeEndTime - g_gameClock.time;
        if (timeLeft < g_gameClock.dt) {
            timeLeft = g_gameClock.dt;
        }
        PlaceFramePointInOwnerFrame(grid, (FramePoint*)target, (Vec4*)&targetPoint, timeLeft);
        FindNearestAcceptedPointOnSegment(grid, (Vec4*)&targetPoint, (Vec4*)&aimPoint, &cell, &dist);
        BlendCellCornerRecords(grid, cell, &aimPoint);
    }
}

// Aims along a path: takes the player's position into the path curve object's frame, asks the
// curve (findNearestNearLength) for its nearest point from the position *curvePos and updates it,
// converts that point into the player's frame, limits it to the grid and blends the cell's corner
// poses there.
void TrackAimTargetPoint(Player* self, AimBlendGrid* grid, PathCurveObject* path, f32* curvePos)
{
    Vec4 local;
    Vec4 onCurve;
    Quad16 targetPoint;
    Quad16 aimPoint;
    GridCell* cell;
    f32 dist;
    TransformPointBetweenFrames(0, (PlacedObject*)path->parent, &self->worldPos, &local);
    PathCurve* curve = path->curve;
    if (curve->vt->findNearestNearLength != 0) {
        curve->vt->findNearestNearLength(curve, *curvePos, &local, 0, &onCurve, 0, 0, curvePos);
    }
    TransformPointBetweenFrames((PlacedObject*)path->parent, (PlacedObject*)self, &onCurve, (Vec4*)&targetPoint);
    FindNearestAcceptedPointOnSegment(grid, (Vec4*)&targetPoint, (Vec4*)&aimPoint, &cell, &dist);
    BlendCellCornerRecords(grid, cell, &aimPoint);
}
