// SPDX-License-Identifier: CC0-1.0
// The source file from 0x198980 to 0x19D410, built whole (layout/us/files.tsv): one file between
// two exact edges, which could be several. It holds the object sets (class 0x2C) and the
// classes built on them (0x2D, 0x2E), classes 0x5C and 0x5D, class 0x17, class 0x71, the fleeing
// critter (class 0x41), its hiding places (class 0x7C) and class 0x8B with the VU0 helpers only it and
// TrackAimTargetObject/TrackAimTargetPoint call. Its .rodata (0x24C870 to 0x24C930) is the jump tables of
// ControlVaultDials, UpdateFleeingCritter and SetFleeingCritterState and the FLT_MAX literal of
// InitRail; its .data (0x26A910 to 0x26ABF0) is the globals below, all initialized. Its name
// is ours, after its largest family under that class's former name, the object gatherer (class
// 0x41, the fleeing critter); none of its families names the whole.
#include "common.h"
#include "class_id.h"
#include "flag_table.h"
#include "assist_controller.h"
#include "game_clock.h"
#include "player_state.h"
#include "switched_collider.h"
#include "object_set.h"
#include "fleeing_critter.h"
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
#include "scaled_transform.h"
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
#include "functions/power_up.h"
#include "functions/step_sequence.h"
#include "functions/assist_controller.h"
#include "functions/object_list.h"
#include "functions/pose_source.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/sound_system.h"
#include "power_up.h"
#include "math_constants.h"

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

// A clue bottle's keyframe objects (its bob), ids 0x318 up to 0x337, and its script event on
// collection.
#define CLUE_BOTTLE_KEYFRAME_FIRST 0x318
#define CLUE_BOTTLE_KEYFRAME_END 0x338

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

extern FlagTable g_flagTable;   // flagged_object.cpp defines it as two byte arrays
extern s32 g_binocucomScreenOpen;
extern s32 g_memoryChecksumFailed;

Mat4A MultiplyMatrices(const Mat4A& a, const Mat4A& b);

// The file's .data. g_objectSetPushSpeed and g_objectSetLiftSpeed are read by the VU0 function
// UpdateObjectSet, g_clueBottleReachRadius by UpdateClueBottle, g_critterTurnRamp and g_critterApproachCurve by StepFleeingCritter and
// UpdateFleeingCritter.
f32 g_objectSetPushSpeed = 100.0f;
f32 g_objectSetLiftSpeed = 0.0f;
ObjectLink g_stateWalkerObjectLoadLinks[1] = { { 0x0, 0x22B, 0x2D0 } };
ObjectLink g_stateWalkerObjectStartLinks[1] = { { 0x0, 0x22D, 0x2D8 } };
ObjectLink g_stateWalkerGroupLoadLinks[1] = { { 0x0, 0x22C, 0x2D4 } };
ObjectLink g_clueBottleLinks[1] = { { 0x0, 0x339, 0x5BC } };
f32 g_clueBottleSpinRange[2] = { 0.8f, 1.2f };
f32 g_clueBottleBobJitterRange[2] = { 0.9f, 1.1f };
f32 g_clueBottleReachRadius = 300.0f;
CollectFlightParams g_clueBottleEffectParams = { { 0.85f, 0.75f, 100.0f, 0.0f, 1.0f, -3.0f, 0.0f, 0.0f, -1.0f, 2.0f, 0.0f, 0.0f, 1.0f, 3.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, -1.2f, 0.25f, 0.0f }, (void (*)(void*))RecordClueBottleFound };
// The vault rewards in the order of Vault::rewardSequences (g_vaultLinks gives each row's sequence
// link from 0x3A2 on). Rows 4 (Invisibility, a boss's) and 17 to 22 have no link; row 10 is
// VAULT_REWARD_CLUE_BOTTLE_MAGNET, which no vault gives (it is outside VAULT_REWARD_ALL), with
// a link of its own (0x3AD).
s32 g_vaultRewardTable[28] = {
    VAULT_REWARD_DIVE, VAULT_REWARD_ROLL, VAULT_REWARD_SLOW_MOTION, VAULT_REWARD_DIVE_COLLECTION,
    VAULT_REWARD_INVISIBILITY, VAULT_REWARD_COIN_MAGNET, VAULT_REWARD_MINE, VAULT_REWARD_FAST,
    VAULT_REWARD_WATER_SAFETY, VAULT_REWARD_DECOY, VAULT_REWARD_CLUE_BOTTLE_MAGNET, VAULT_REWARD_ELECTRIC_ROLL,
    VAULT_REWARD_COMPUTER_HACKING, VAULT_REWARD_INVISIBLE_MOVE, VAULT_REWARD_PERPETUAL_SLOW, VAULT_REWARD_DEFY_GRAVITY,
    VAULT_REWARD_STUN, 0, 0, 0, 0, 0, 0,
    VAULT_REWARD_BLUEPRINTS_4, VAULT_REWARD_BLUEPRINTS_1, VAULT_REWARD_BLUEPRINTS_2, VAULT_REWARD_BLUEPRINTS_3,
    VAULT_REWARD_POLICE_FILE,
};
// The links StartVault resolves for a Vault, and two zero words after them that nothing reads.
struct VaultLinkTable { ObjectLink e[26]; s32 end[2]; };
VaultLinkTable g_vaultLinks = { {
    { 0, 0x376, 0x610 }, { 0, 0x37C, 0x618 }, { 4, 0x377, 0x61C }, { 4, 0x378, 0x628 }, { 4, 0x379, 0x634 }, { 6, 0x3A2, 0x768 }, { 6, 0x3A4, 0x76C }, { 6, 0x3A5, 0x770 }, { 6, 0x3A6, 0x774 }, { 6, 0x3A7, 0x77C }, { 6, 0x3A8, 0x780 }, { 6, 0x3A9, 0x784 }, { 6, 0x3AB, 0x788 }, { 6, 0x3AC, 0x78C }, { 6, 0x3AD, 0x790 }, { 6, 0x3AE, 0x794 }, { 6, 0x3AF, 0x798 }, { 6, 0x3B0, 0x79C }, { 6, 0x3B1, 0x7A0 }, { 6, 0x3B2, 0x7A4 }, { 6, 0x3B3, 0x7A8 }, { 6, 0x3B4, 0x7C4 }, { 6, 0x3B5, 0x7C8 }, { 6, 0x3B6, 0x7CC }, { 6, 0x3B7, 0x7D0 }, { 6, 0x3D8, 0x7D4 } }, { 0, 0 } };
ObjectLink g_fleeingCritterLoadLinks[1] = { { 0x0, 0x268, 0x5EC } };
ObjectLink g_fleeingCritterStartLinks[1] = { { 0x4, 0x267, 0x5FC } };
f32 g_critterTurnRamp[4] = { 12.0f, 0.0f, 0.12f, 0.0f };
f32 g_critterApproachCurve[4] = { 500.0f, 1.0f, 0.0f, 0.0f };
s32 g_aimBlendGridMarkers[2] = { 0x130, 0x132 };
s32 g_aimBlendGridRangeCounts[2] = { 2, 0 };
s32 g_aimBlendGridRangeOffsets[4] = { 0x10, 0, 0, 0 };

// Initializes an object set: the collider, and the set starts active.
void InitObjectSet(ObjectSet* self)
{
    InitCollider(self);
    self->activated = 1;
}

// Loads an object set: the collider and its member group, then gathers every child whose class
// carries CLASS_FLAG_ANIMATION into the set's found list, resolving and starting each.
void LoadObjectSet(ObjectSet* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    FindOrBuildMemberGroup(&self->memberGroup, self);
    ListWalkFrame frame(&self->children);
    frame.cursor = (s32)self->children.head + frame.link;
    BaseObject* child = (BaseObject*)self->children.head;
    while (child != 0) {
        if (child->desc->flags & CLASS_FLAG_ANIMATION) {
            s32 count = self->foundCount;
            self->found[count] = child;
            self->foundCount = count + 1;
            StartAndDetachObject(child);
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
        void* member = FindNearestObjectById(self->world, self->keys[i], self);
        if (member != 0) {
            self->found[self->foundCount++] = (BaseObject*)member;
        }
    }
}

// Starts an object set: the placed object, then each member (noting a member whose animation has
// a screen fade), and turns the set off when it is not attached.
void StartObjectSet(ObjectSet* self)
{
    s32 i;

    StartPlacedObject(self);
    for (i = 0; i < self->foundCount; i++) {
        void* member = self->found[i];
        if (HasAnimationScreenFade((Animation*)member)) {
            self->hasScreenFadeMember = 1;
        }
        StartAndDetachObject((BaseObject*)member);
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
// notifies the member group and sends script event SCRIPT_EVENT_ACTIVATED.
void CollectObjectSet(ObjectSet* self)
{
    ((SlotFn*)self->desc)[7](self);
    s32 i = self->foundCount;
    for (i--; i >= 0; i--) {
        FindOrCreateSeekedAnimationPlayer(self->found[i], 0, 1, 0, 0.0f, 1.0f);
    }
    ((SlotFn*)self->desc)[OBJECT_SET_SLOT_NOTIFY_TARGET](self);
    TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, 0);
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

// Passes the notification on. When an animation ends it marks the members the message names, and
// when the message is the player's state animation player it stops listening to the player
// (slot 24) and notes that it ended.
void HandleObjectSetNotification(ObjectSet* self, s32 msg, ObjectMessage* message)
{
    HandlePlacedObjectNotification(self, msg, message);
    if (msg == OBJECT_NOTIFY_ANIMATION_ENDED) {
        for (s32 i = 0; i < self->foundCount; i++) {
            if (message->key == (s32)self->found[i]) {
                self->memberAnimationEnded[i] = 1;
            }
        }
        Player* player = g_player;
        if (player != 0) {
            if (message == player->stateAnimPlayer) {
                player->desc->removeListener(player, self);
                self->playerAnimationEnded = 1;
            }
        }
    }
}

// Slot 56: an object set ignores agents and child group objects, and nothing else.
s32 TestObjectSetIgnoresContact(ObjectSet* self, void* other)
{
    if (IsObjectOfKind((BaseObject*)other, CLASS_AGENT) != 0 || IsObjectOfKind((BaseObject*)other, CLASS_CHILD_GROUP_OBJECT) != 0) {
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

// Initializes a flagged object set: the object set, and a free bit of the flag table for it.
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
    self->objectCount = GatherObjectsOfClass(self->world, OBJECT_SEARCH_DESCENDANTS, CLASS_STATE_WALKER_OBJECT, self, STATE_WALKER_GROUP_MAX, self->objects);
    s32 i;
    StateWalkerObject* object;
    for (i = 0; i < self->idCount; i++) {
        object = (StateWalkerObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST, self->ids[i], self);
        if (object != 0) {
            u32 count = self->objectCount;
            if (count < STATE_WALKER_GROUP_MAX) {
                self->objects[count] = (StateWalkerObject*)object;
                self->objectCount = count + 1;
            }
        }
    }
    s32 startKey = (g_currentEpisode->flags & self->flagMask) ? STATE_WALKER_GROUP_KEY_SET : STATE_WALKER_GROUP_KEY_UNSET;
    for (i = 0; i < self->objectCount; i++) {
        object = self->objects[i];
        object->walker = CreateStateWalker(object->stateGraph, object, -1, 0);
        SetStateWalkerTarget(object->walker, startKey);
    }
    self->walker = CreateStateWalker(self->graph, self, -1, 0);
    SetStateWalkerTarget(self->walker, startKey);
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
        QueuePlayerWalkerActivation(g_player, group);
    }
}

// Initializes a clue bottle: the object set, and the next number among the level's bottles.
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
        void* keyframe = FindFirstObjectById(self->world, OBJECT_SEARCH_DESCENDANTS, id, self);
        if (keyframe == 0) {
            break;
        }
        s32 count = self->keyframeCount;
        id++;
        ((void**)self->keyframes)[count] = keyframe;
        self->keyframeCount = count + 1;
        StartAndDetachObject((BaseObject*)keyframe);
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
    self->spinAngle = RandomFloatInRange(-PI, PI);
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

// Slot 17 of the clue bottle: the object set's update, and with VAULT_REWARD_CLUE_BOTTLE_MAGNET (a
// reward no code gives) a bottle within g_clueBottleReachRadius of the pickup reach is collected
// unless it is moving away from the reacher faster than 50, as Coin Magnet takes coins.
void UpdateClueBottle(ClueBottle* self, f32 dt)
{
    Vec4 targetMotion;
    Vec4 bottleMotion;
    UpdateObjectSet(self, dt);
    if ((GetUsableVaultRewards() & VAULT_REWARD_CLUE_BOTTLE_MAGNET) == 0) {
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
    // The first-bottle scene not yet seen.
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
    StepSequence* scene = (StepSequence*)FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_DESCENDANTS, sequenceId, 0);
    if (scene != 0) {
        TriggerStepSequence(scene);
    }
}

// Slot 73 (descriptor word OBJECT_SET_SLOT_COLLECT): collects a clue bottle: shows the bottle
// counter and starts the collect effect at the bottle's anchor (with its sound for the level's last
// bottle), which ends in RecordClueBottleFound, or records it at once when no effect is free; then
// collects the set.
void CollectClueBottle(ClueBottle* self)
{
    Quad16 effectPos;
    g_clueBottleCaption.vt->show(&g_clueBottleCaption);
    Effect* effect = CreateEffect(0x10, 0);
    if (effect != 0) {
        if (g_currentLevel->clueBottlesFound + 1 >= g_currentWorld->clueBottleCount) {
            StartSoundEffect(SOUND_LAST_BOTTLE_COLLECTED, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        }
        effect->source = self;
        effect->params = &g_clueBottleEffectParams;
        TransformPointBetweenFrames(self, 0, &((PlacedObject*)self->anchorObject)->pos, (Vec4*)&effectPos);
        effect->vt->init(effect, &effectPos, 1.0f, 0);
        effect->object = (BaseObject*)self->anchorObject;
    } else {
        RecordClueBottleFound(self);
    }
    CollectObjectSet(self);
}

// Collects the clue bottle through its slot 73 (a script function).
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
        level->clueBottlesFound++;
    }
    s32 i = self->foundCount;
    for (i--; i >= 0; i--) {
        FindOrCreateSeekedAnimationPlayer(self->found[i], 0, 1, 0, 0.0f, 1.0f);
    }
    TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, 0);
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

// A clue bottle's bob keyframe object: its position and rotation.
struct SpinKeyframe {
    u8 pad00[0x40];
    Vec4 pos;               // 0x40
    Mat3 rot;               // 0x50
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
void SpinClueBottleTransform(ClueBottle* self, void* camera, void* transformIn)
{
    Mat3 spin;
    Mat3 turned;
    ScaledTransform transform;
    if (self->flags & ((u64)0x8000 << 17)) {
        return;
    }
    self->spinAngle = self->spinAngle + self->spinSpeed * g_gameClock.dt;
    BuildAxisAngleMatrix(&g_unitZVector, self->spinAngle, &spin);
    MulRotation(&turned, self->worldRot, spin);
    if (self->parent != 0) {
        RotateMatrixUpright(&turned, 0, &turned);
    }
    BuildPlacedObjectTransform(self, (Quad16*)transformIn, &transform);
    BuildMatrixFromRotationAndTranslation(&self->worldPos, &turned, (Mat4A*)&transform);
    if (self->keyframeCount > 0) {
        Mat4A bob;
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
        BuildMatrixFromRotationAndTranslation(&keyframe->pos, &keyframe->rot, &bob);
        *(Mat4A*)&transform = MultiplyMatrices(*(Mat4A*)&transform, bob);
    }
    ApplyPlacedObjectTransform(self, (Camera*)camera, &transform);
}

// The code ending in Up ("Collect All Clue Bottles in Current Level"): marks every clue bottle
// of the level found (up to 256, last first), turns off the holder a bottle sits in, then shows
// the bottle counter.
void CollectAllClueBottles(void)
{
    void* bottles[0x100];
    s32 i = GatherObjectsOfClass(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD, CLASS_CLUE_BOTTLE, 0, 0x100, bottles) - 1;
    // Walked from the last bottle back to the first.
    if (i >= 0) {
        BaseObject** slot = (BaseObject**)(i * 4 + (s32)bottles);
        do {
            MarkClueBottleFound((ClueBottle*)*slot);
            if ((*slot)->parent != 0) {
                if (IsObjectOfKind((*slot)->parent, CLASS_MASKED_COLLIDER) != 0) {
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
    s64 withReward = g_saveData->vaultRewards | reward;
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
// every level open. In the hideout (the element stack's resume state) it reloads the level, so
// that the episode choice shows them.
void UnlockAllLevels()
{
    for (s32 i = 0; i < 6; i++) MarkEpisodeVisited(i);
    if (g_elementStack.resumeState == ELEMENT_STACK_HIDEOUT) ReloadLevel(0);
}

// Initializes a vault: the switched collider, with its trigger and extra ids unset (-1).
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
    self->object = FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_DESCENDANTS, VAULT_DIAL_OBJECT_ID, (void*)self->owner);
    StartAndDetachObject(self->object);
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
            StepSequence* line = (StepSequence*)FindNearestObjectById(self->world, group->keys[k], self);
            if (line) {
                group->list[group->n++] = line;
            }
        }
        if (group->n > 0)
            group->pick = RandomIntInRange(0, group->n - 1);
    }
    self->extraObject = (void*)FindNearestObjectById(self->world, self->extraId, self);
    self->triggerObject = FindNearestObjectById(self->world, self->triggerId, self);
    BaseObject* trigger = self->triggerObject;
    if (trigger)
        trigger->desc->addListener(trigger, self);
    if (LEVEL_KEY(g_saveData->episodeIndex, g_saveData->levelIndex) == 3) {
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
        self->queue[count] = (StepSequence*)line;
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
            QueueVaultLine(self, FindNearestObjectById(g_currentWorld, SEQUENCE_VAULT_FIRST, self));
        } else if ((flags & ONCE_SCENE_VAULT_SECOND) == 0) {
            QueueVaultLine(self, FindNearestObjectById(g_currentWorld, SEQUENCE_VAULT_SECOND, self));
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
        else if (pad->pressed & PAD_BUTTON_CIRCLE)
            move = VAULT_MOVE_NEXT_DIAL;
        else if (pad->pressed & PAD_BUTTON_SQUARE)
            move = VAULT_MOVE_PREVIOUS_DIAL;
        else if (pad->pressed & PAD_BUTTON_TRIANGLE)
            move = VAULT_MOVE_UP;
        else if (pad->pressed & PAD_BUTTON_CROSS)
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
        TriggerStepSequence(self->queue[0]);
        self->queueCount--;
        CopyMemory(&self->queue[0], &self->queue[1], self->queueCount * sizeof(self->queue[0]));
    }
}

// Any episode's blueprints (VAULT_REWARD_BLUEPRINTS_1..4).
#define VAULT_REWARD_BLUEPRINTS_ANY 0xF0000000

// Notification handler of the vault: after the base handler, the trigger object's step either puts
// Sly at the vault (when seatsPlayer is set) or plays the next line of a reaction group chosen by
// the share of the level's clue bottles found: under half, under 80 percent, more, all but one
// (only before any blueprints), all, or all with the last vault still locked (IsLastVaultLocked).
void HandleVaultNotification(Vault* self, s32 kind, s32* message)
{
    HandleSwitchedColliderNotification(self, kind, message);
    if (kind == OBJECT_NOTIFY_ZONE_ACTIVATED && message[1] == (s32)self->triggerObject) {
        if (self->seatsPlayer != 0 && g_player != 0) {
            g_player->vault = self;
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
                *group->list[group->pick]->playedSlot = 0;
                TriggerStepSequence(group->list[group->pick]);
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

// What OpenVault starts once a vault with a reward opens: the object (in its group, unattached
// ones included) with one of these ids, the Police File's own sequence or every other vault's.
#define VAULT_OPENED_SEQUENCE_POLICE_FILE 0x37E
#define VAULT_OPENED_SEQUENCE_PAGE 0x37F

// Opens the vault (when the combination is right): the walker goes to its opening key and the
// trigger is released. With a reward it counts the vault in the episode, adds the reward to
// GameProgress::vaultRewards, records the level's vault opened (LEVEL_FLAG_VAULT), marks the first
// or second vault opened, unlocks the every-vault goal reward when due, starts the opened sequence
// (the Police File's, or else the page's along with a save) and queues the reward's own sequence.
void OpenVault(Vault* self)
{
    // The vault is open; the trigger is no longer heard and the queue is dropped.
    SetStateWalkerTarget(self->stateWalker, VAULT_KEY_OPENING);
    if (self->triggerObject == 0) {
        self->queueCount = 0;
    } else {
        BaseObject* trigger = self->triggerObject;
        trigger->desc->removeListener(trigger, self);
        self->triggerObject = 0;
        self->queueCount = 0;
    }

    if (g_binocucomScreenOpen != 0) {
        PopStackElement(&g_elementStack);
    }
    // Record the reward, count the vault, and queue the lines for it.
    if ((self->reward & VAULT_REWARD_ALL_MASK) != 0) {
        GameProgress* progress = g_saveData;
        g_currentEpisode->vaultsOpened++;
        progress->vaultRewards |= self->reward;
        self->world->vault = 0;
        g_currentLevel->flags |= LEVEL_FLAG_VAULT;

        s32 options = progress->optionFlags;
        if ((options & ONCE_SCENE_VAULT_FIRST) == 0) {
            progress->optionFlags = options | ONCE_SCENE_VAULT_FIRST;
        } else if ((options & ONCE_SCENE_VAULT_SECOND) == 0) {
            progress->optionFlags = options | ONCE_SCENE_VAULT_SECOND;
        }

        if (ComputeCompletedGoals() & LEVEL_FLAG_VAULT) {
            UnlockGoalRewards(LEVEL_FLAG_VAULT);
        }

        s32 sequenceId = VAULT_OPENED_SEQUENCE_POLICE_FILE;
        if (self->reward != VAULT_REWARD_POLICE_FILE) {
            sequenceId = VAULT_OPENED_SEQUENCE_PAGE;
            StartMemoryCardSave(&g_memoryCard);
        }

        BaseObject* sequence = (BaseObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_DESCENDANTS, sequenceId, self);
        if (sequence != 0) {
            sequence->desc->addToParent(sequence);
        }

        if (self->rewardIndex >= 0) {
            QueueVaultLine(self, self->rewardSequences[self->rewardIndex]);
        }
    }
}

// Rail::maxHeightAbove when the rail has no height limit (FLT_MAX).
#define RAIL_NO_HEIGHT_LIMIT F32_MAX

// Initializes a rail, with no steering guide and no height limit.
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

// Starts the rail and looks up its steering guide by id, if it has one.
void StartRail(Rail* self)
{
    StartObject(self);
    if (self->steerGuideId != -1)
        self->steerGuide = (PathCurveObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST, self->steerGuideId, self);
}

// Copies the rail's data but keeps its own list link.
void CopyRail(Rail* self, Rail* src)
{
    PathCurveObjectLink link = self->link;
    CopyObjectData(self, src);
    self->link = link;
}

// The critter's idle sound (UpdateFleeingCritter) and the sound of its catch (SetFleeingCritterState).
#define CRITTER_SOUND_IDLE 0x3B
#define CRITTER_SOUND_CAUGHT 0x3A
// The ids of the frames it draws itself with (LoadFleeingCritter): the wandering cycle below
// CRITTER_FLEE_FRAME_FIRST_ID, the fleeing cycle from it to CRITTER_FRAME_LAST_ID.
#define CRITTER_FRAME_FIRST_ID 0x269
#define CRITTER_FLEE_FRAME_FIRST_ID 0x279
#define CRITTER_FRAME_LAST_ID 0x287

// The next idle sound: about three seconds from now (RandomGaussian around clock + 3, spread 1,
// limited to 2.5 either side).
static inline f32 NextCritterSoundTime()
{
    return RandomGaussian(g_gameClock.time + 3.0f, 1.0f, 2.5f);
}

// Initializes the collider with idle times 0.5 to 1.0 s, the first idle sound about three seconds
// ahead, and the assist controller's choice of coins to drop.
void InitFleeingCritter(FleeingCritter* self)
{
    InitCollider(self);
    self->idleTimeMax = 1.0f;
    self->idleTimeMin = 0.5f;
    self->nextSoundTime = NextCritterSoundTime();
    self->coinDropCount = COIN_DROP_ASSISTED;
}

// Loads the collider, joins its member group, resolves its links, and gathers its frames (ids
// CRITTER_FRAME_FIRST_ID to CRITTER_FRAME_LAST_ID), started, into the wandering and the fleeing
// cycle.
void LoadFleeingCritter(FleeingCritter* self, BufferedStream* stream)
{
    s32 id = CRITTER_FRAME_FIRST_ID;
    LoadCollider(self, stream);
    FindOrBuildMemberGroup(&self->group, self);
    ResolveObjectLinks(self, 1, g_fleeingCritterLoadLinks);
    for (; id <= CRITTER_FRAME_LAST_ID; id++) {
        void* frameObject = FindDescendantById(self->world, id, self);
        if (frameObject != 0) {
            StartAndDetachObject((BaseObject*)frameObject);
            if (id < CRITTER_FLEE_FRAME_FIRST_ID) {
                self->wanderFrames[self->wanderFrameCount++] = (PlacedObject*)frameObject;
            } else {
                self->fleeFrames[self->fleeFrameCount++] = (PlacedObject*)frameObject;
            }
        }
    }
}

// Resolves its links and starts the placed object, then starts wandering, its frames counted from here.
void StartFleeingCritter(FleeingCritter* self)
{
    ResolveObjectLinks(self, 1, g_fleeingCritterStartLinks);
    StartPlacedObject(self);
    self->state = CRITTER_STATE_NONE;
    SetFleeingCritterState(self, CRITTER_STATE_WANDER);
    self->frameAdvancePos = self->worldPos;
}

// Registers the collider and appends it to the world's critters.
void AddFleeingCritter(FleeingCritter* self)
{
    RegisterCollider(self);
    AppendToList(&self->world->fleeingCritters, self);
}

// Unregisters the collider and removes it from the world's critters.
void RemoveFleeingCritter(FleeingCritter* self)
{
    UnregisterCollider(self);
    RemoveFromList(&self->world->fleeingCritters, self);
}

// Copies the collider but keeps this critter's own link in the world's list of critters.
void CopyFleeingCritter(FleeingCritter* self, FleeingCritter* src)
{
    PackedS64 link = self->critterLink;
    CopyCollider(self, src);
    self->critterLink = link;
}

// A hiding place a critter can flee to (a hiding place, class 0x7C, ChooseFleeingCritterHidingPlace): a point
// in the frame of an object.
struct HidingPlace {
    u8 pad00[0x18];
    void* frame;            // 0x18: the object whose frame pos is in
    u8 pad1C[0x40 - 0x1C];
    Vec4 pos;              // 0x40
};

// Where the critter's hiding place is in the world now.
static inline void GetCritterHidingPoint(FleeingCritter* self, Vec4* out)
{
    HidingPlace* place = (HidingPlace*)self->hidingPlace;
    TransformPointBetweenFrames((PlacedObject*)place->frame, 0, &place->pos, out);
}

// Physics step of the critter: after the collider step it turns, in the horizontal plane, toward
// its wander point (wandering) or its hiding place (fleeing), and otherwise steers its rotation
// toward zero.
void StepFleeingCritter(FleeingCritter* self, f32 dt)
{
    Vec4 toGoal;
    Mat3 basis;
    Vec4 goal;
    StepCollider(self, dt);
    switch (self->state) {
    case CRITTER_STATE_WANDER:
        Vu0::Q(toGoal) = Vu0::Sub(Vu0::Q(self->wanderPoint), Vu0::Q(self->worldPos));
        toGoal.z = 0.0f;
        BuildBasisFromX(&toGoal, &basis);
        TurnColliderTowardRotation(self, dt, &basis, g_critterTurnRamp);
        break;
    case CRITTER_STATE_FLEE:
        GetCritterHidingPoint(self, &goal);
        Vu0::Q(toGoal) = Vu0::Sub(Vu0::Q(goal), Vu0::Q(self->worldPos));
        toGoal.z = 0.0f;
        BuildBasisFromX(&toGoal, &basis);
        TurnColliderTowardRotation(self, dt, &basis, g_critterTurnRamp);
        break;
    default:
        SteerColliderTowardRotation(self, 0, 0, &g_zeroVector, self->rotationSpring->gains, dt);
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

// How near the active collider (half a second ahead) scares an idle or wandering critter, and
// how far it must be before a hidden one comes out.
#define CRITTER_SCARE_RADIUS 300.0f
#define CRITTER_SAFE_RADIUS 600.0f

// The squared distance between two points.
static inline f32 CritterDistanceSquared(Vec4& a, Vec4& b)
{
    return Vu0::ToFloatMoved(Vu0::Dot(Vu0::Sub(Vu0::Q(a), Vu0::Q(b)), Vu0::Sub(Vu0::Q(a), Vu0::Q(b))));
}

// Slot 17 of the critter, each frame: its idle sound, its state's transitions (it and its
// neighbors flee to a hiding place once the active collider comes within CRITTER_SCARE_RADIUS),
// and its speed.
void UpdateFleeingCritter(FleeingCritter* self, f32 dt)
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
    if (state < CRITTER_STATE_CAUGHT) {
        if (state >= CRITTER_STATE_IDLE && self->nextSoundTime < g_gameClock.time) {
            StartSoundEffect(CRITTER_SOUND_IDLE, 0, self, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            self->nextSoundTime = NextCritterSoundTime();
        }
    }
    // The collider comes near an idle or wandering critter: it and those near it flee.
    if (threat != 0 && (u32)state <= CRITTER_STATE_WANDER && CritterDistanceSquared(threatPos, self->worldPos) < CRITTER_SCARE_RADIUS * CRITTER_SCARE_RADIUS) {
        ListFrame frame;
        BeginListWalk::Of(&frame, &self->world->fleeingCritters);
        FleeingCritter* other;
        while ((other = NextInList<FleeingCritter>::Of(&frame)) != 0) {
            if (self != other) {
                s32 near = CritterDistanceSquared(other->worldPos, self->worldPos) < self->neighborRadius * self->neighborRadius;
                if (near) {
                    SetFleeingCritterState(other, CRITTER_STATE_FLEE);
                }
            }
        }
        state = CRITTER_STATE_FLEE;
        g_activeListFrames = frame.prev;
    } else {
        s32 side;
        s32 stuck;
        switch (state) {
        // Idle: wander once the time is up.
        case CRITTER_STATE_IDLE:
            if (self->stateEndTime < g_gameClock.time) {
                state = CRITTER_STATE_WANDER;
            }
            break;
        // Wandering: hop forward when stuck on the ground; rest when the time is up or the point is
        // reached (within 20 horizontally).
        case CRITTER_STATE_WANDER: {
            stuck = 0;
            if (self->frame == 0 && self->stateStartTime + 0.5f < g_gameClock.time && Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->velocity))) < self->wanderSpeed * 0.1f) {
                stuck = FindColliderFloorContact(self, 0, &side) != 0;
            }
            if (stuck) {
                Vec4 hop;
                Vu0::Q(hop) = Vu0::MulXSum(Vu0::Q(self->worldRot.r[0]), Vu0::Scalar(self->wanderSpeed * 0.7f), Vu0::Q(g_unitZVector), Vu0::ScalarAt(self->upwardPush));
                self->desc02()->setVelocity(self, &hop);
                break;
            }
            if (self->stateEndTime < g_gameClock.time) {
                state = CRITTER_STATE_IDLE;
                break;
            }
            if (Vu0::ToFloatMoved(Vu0::DotXY(Vu0::Sub(Vu0::Q(self->wanderPoint), Vu0::Q(self->worldPos)), Vu0::Sub(Vu0::Q(self->wanderPoint), Vu0::Q(self->worldPos)))) < 20.0f * 20.0f) {
                state = CRITTER_STATE_IDLE;
            }
            break;
        }
        // Fleeing: hop when stuck; wander again when the time is up; hide once inside the place.
        case CRITTER_STATE_FLEE: {
            stuck = 0;
            if (self->frame == 0 && self->stateStartTime + 0.7f < g_gameClock.time && Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(self->velocity))) < self->fleeSpeed * 0.3f) {
                stuck = FindColliderFloorContact(self, 0, &side) != 0;
            }
            if (stuck) {
                Vec4 hop;
                Vu0::Q(hop) = Vu0::MulXSum(Vu0::Q(self->worldRot.r[0]), Vu0::Scalar(self->fleeSpeed * 0.5f), Vu0::Q(g_unitZVector), Vu0::ScalarAt(self->upwardPush));
                self->desc02()->setVelocity(self, &hop);
                break;
            }
            if (self->stateEndTime < g_gameClock.time) {
                state = CRITTER_STATE_WANDER;
                break;
            }
            if (self->hidingPlace != 0 && TestPointAgainstObjectShape((FleeingCritter*)self->hidingPlace, &self->worldPos) != 0) {
                state = CRITTER_STATE_HIDDEN;
            }
            break;
        }
        case CRITTER_STATE_CAUGHT:
            break;
        // Hidden: come out and wander after the time once the collider is farther than
        // CRITTER_SAFE_RADIUS (the walk over the critters tests this critter's own distance,
        // under the scare radius, which then always fails); else stay still.
        case CRITTER_STATE_HIDDEN:
            if (self->stateEndTime < g_gameClock.time && threat != 0 && CRITTER_SAFE_RADIUS * CRITTER_SAFE_RADIUS < CritterDistanceSquared(self->worldPos, threat->worldPos)) {
                ListFrame frame;
                s32 anyScared = 0;
                BeginListWalk::Of(&frame, &self->world->fleeingCritters);
                while (NextInList<FleeingCritter>::Of(&frame) != 0) {
                    if (CritterDistanceSquared(self->worldPos, threat->worldPos) < CRITTER_SCARE_RADIUS * CRITTER_SCARE_RADIUS) {
                        anyScared = 1;
                        break;
                    }
                }
                if (anyScared != 0) {
                    self->stateEndTime = g_gameClock.time + RandomFloatInRange(0.2f, 3.0f);
                } else {
                    state = CRITTER_STATE_WANDER;
                }
                g_activeListFrames = frame.prev;
            } else {
                self->desc02()->setVelocity(self, &g_zeroVector);
                self->desc02()->setSpin(self, &g_zeroVector);
            }
            break;
        }
    }
    SetFleeingCritterState(self, state);
    // Wandering and fleeing run toward their point, slower near the hiding place (within 500, the
    // quadratic g_critterApproachCurve) and while still turned away from it.
    switch (state) {
    case CRITTER_STATE_WANDER:
    case CRITTER_STATE_FLEE: {
        f32 speed;
        if (state == CRITTER_STATE_WANDER) {
            Vu0::Q(self->heading) = Vu0::Sub(Vu0::Q(self->wanderPoint), Vu0::Q(self->worldPos));
            speed = self->wanderSpeed;
        } else {
            speed = self->fleeSpeed;
            Vec4 hidingPoint;
            GetCritterHidingPoint(self, &hidingPoint);
            u128 toPlace = Vu0::Sub(Vu0::Q(hidingPoint), Vu0::Q(self->worldPos));
            f32 dist = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(toPlace, toPlace)));
            if (dist < 500.0f) {
                speed = self->fleeSpeed <? (g_critterApproachCurve[0] + dist * (g_critterApproachCurve[1] + dist * g_critterApproachCurve[2]));
            }
            Vu0::Q(self->heading) = toPlace;
        }
        // Full speed facing the heading, none facing away or sideways.
        dir = self->heading;
        Vu0::Q(dir) = Vu0::DivX(Vu0::Q(dir), Vu0::Length(Vu0::Q(dir)));
        f32 facing = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(self->worldRot.r[0]), Vu0::Q(dir)));
        f32 lo = 0.0f;
        f32 hi = 1.0f;
        if (facing < lo) {
            facing = lo;
        } else if (hi < facing) {
            facing = hi;
        }
        self->currentSpeed = facing * speed;
        ResetRootRestFrames(self);
        return;
    }
    case CRITTER_STATE_IDLE:
    case CRITTER_STATE_CAUGHT:
    case CRITTER_STATE_HIDDEN:
        self->currentSpeed = 0.0f;
        return;
    }
}

// Slot 60: a contact whose normal points mostly up (z over 0.7) gets friction 3 while the
// critter wanders, 5 otherwise, and bounce 0.1.
void ComputeFleeingCritterContactValues(FleeingCritter* self, BodyContact* contact)
{
    if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(g_unitZVector), Vu0::Q(contact->normal))) > 0.7f) {
        if (self->state == CRITTER_STATE_WANDER) {
            contact->friction = 3.0f;
        } else {
            contact->friction = 5.0f;
        }
        contact->bounce = 0.1f;
    }
}

extern f32 g_contactSideSigns[];

// Slot 61: on a contact that is floor under this end (its signed normal's z at least 0.7), while
// the critter moves, adds to the end's velocity its heading times minus its speed, kept level
// (the part along its up axis removed).
void ResolveFleeingCritterContact(FleeingCritter* self, BodyContact* contact, s32 index)
{
    ContactEnd* end = &contact->end[index];
    if (contact->normal.z * g_contactSideSigns[index] < 0.7f) {
        return;
    }
    if (0.0001f < self->currentSpeed) {
        Vec4 push;
        Vu0::Q(push) = Vu0::MulX(Vu0::Q(self->worldRot.r[0]), Vu0::Scalar(-self->currentSpeed));
        Vu0::Q(push) = Vu0::Sub(Vu0::Q(push), Vu0::MulX(Vu0::Q(self->worldRot.r[2]), Vu0::Dot(Vu0::Q(push), Vu0::Q(self->worldRot.r[2]))));
        Vu0::Q(end->velocity) = Vu0::Add(Vu0::Q(push), Vu0::Q(end->velocity));
    }
}

// Object flag bit 32: the object is not drawn [inference: the draw slots that test it return].
#define OBJECT_FLAG_HIDE_DRAW 0x100000000ULL

// Slot 0xA0 of the critter (the placement transform): hands its transform to the object that
// shows its state: its idle object while idle, the wandering cycle's current frame while wandering
// and the fleeing cycle's while fleeing (the frame advancing each time the critter has moved
// farther than the state's frame step since the last change: a flipbook run cycle); nothing while
// hidden or when flag bit 32 is set.
void ApplyFleeingCritterTransform(FleeingCritter* self, void* cam, void* xf)
{
    Vec4 transform[4];
    ListFrame frame;
    PlacedObject* obj;
    if (self->state == CRITTER_STATE_HIDDEN) {
        return;
    }
    if (self->flags & OBJECT_FLAG_HIDE_DRAW) {
        return;
    }
    BuildPlacedObjectTransform(self, (Quad16*)xf, (ScaledTransform*)transform);
    switch (self->state) {
    case CRITTER_STATE_IDLE:
        obj = self->idleObject;
        obj->desc02()->applyTransform(obj, cam, transform);
        break;
    case CRITTER_STATE_WANDER: {
        f32 stepSquared = self->wanderFrameStep * self->wanderFrameStep;
        u128 moved = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(self->frameAdvancePos));
        s32 far = stepSquared < Vu0::ToFloatMoved(Vu0::Dot(moved, moved));
        if (far) {
            self->frame = (self->frame + 1) % self->wanderFrameCount;
            Vu0::Q(self->frameAdvancePos) = Vu0::Q(self->worldPos);
        }
        obj = self->wanderFrames[self->frame];
        obj->desc02()->applyTransform(obj, cam, transform);
        break;
    }
    case CRITTER_STATE_FLEE: {
        f32 stepSquared = self->fleeFrameStep * self->fleeFrameStep;
        u128 moved = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(self->frameAdvancePos));
        s32 far = stepSquared < Vu0::ToFloatMoved(Vu0::Dot(moved, moved));
        if (far) {
            self->frame = (self->frame + 1) % self->fleeFrameCount;
            Vu0::Q(self->frameAdvancePos) = Vu0::Q(self->worldPos);
        }
        obj = self->fleeFrames[self->frame];
        obj->desc02()->applyTransform(obj, cam, transform);
        break;
    }
    default:
        return;
    }
}

// Object event slot of the critter (it is hit): the first time, it is caught and sends kind 6,
// with the event's position and velocity, to its group's object; always returns 1 (handled).
s32 HandleFleeingCritterObjectEvent(FleeingCritter* self, ObjectEvent* event)
{
    SlotMessage message;
    if (self->state != CRITTER_STATE_CAUGHT) {
        SetFleeingCritterState(self, CRITTER_STATE_CAUGHT);
        BaseObject* groupObject = (BaseObject*)self->group;
        if (groupObject != 0) {
            message.flags = SPAWN_MESSAGE_DIRECTION | SPAWN_MESSAGE_POINT;
            message.vb = event->pos;
            message.va = event->velocity;
            groupObject->desc->receiveMessage(groupObject, &message);
        }
    }
    return 1;
}

// Picks the hiding place to flee to: of the world's hiding places within neighborRadius, the one
// whose segment from the critter passes farthest from the active collider (among those whose
// segment is nearest the collider at the critter's own end, the nearest place), kept in hidingPlace.
void ChooseFleeingCritterHidingPlace(FleeingCritter* self)
{
    ListFrame frame;
    Vec4 point;
    f32 along;
    f32 dist;
    f32 bestDist;
    f32 bestAlong;
    f32 bestLen;
    HidingPlace* best;
    if (GetActiveSwitchedCollider() == 0) {
        return;
    }
    best = 0;
    bestDist = 0.0f;
    BeginListWalk::Of(&frame, &self->world->hidingPlaces);
    HidingPlace* place;
    while ((place = NextInList<HidingPlace>::Of(&frame)) != 0) {
        TransformPointBetweenFrames((PlacedObject*)place->frame, 0, &place->pos, &point);
        f32 reach = self->neighborRadius;
        f32 reachSquared = reach * reach;
        u128 offset = Vu0::Sub(Vu0::Q(point), Vu0::Q(self->worldPos));
        s32 far = reachSquared < Vu0::ToFloatMoved(Vu0::Dot(offset, offset));
        if (!far) {
            // How far the collider is from the segment critter -> place, and where along it.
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
    self->hidingPlace = best;
    g_activeListFrames = frame.prev;
}

// Hides the critter in its hiding place (suspend non-zero: it leaves the world's critters and its
// companion object is turned off) or brings it out (it rejoins the list, its companion is turned on
// and it is placed clear of contacts at the hiding place). Its collider and all its parts are
// listed or unlisted accordingly, and its velocities zeroed.
void SetFleeingCritterHidden(FleeingCritter* self, s32 suspend)
{
    if (suspend != 0) {
        RemoveFromList(&self->world->fleeingCritters, self);
        self->companionObject->desc->removeFromParent(self->companionObject);
    } else {
        Quad4 hidingPoint;
        AppendToList(&self->world->fleeingCritters, self);
        self->companionObject->desc->addToParent(self->companionObject);
        GetCritterHidingPoint(self, (Vec4*)&hidingPoint);
        PlaceColliderClearOfContacts((Collider*)self, (Vec4*)&hidingPoint, (Vec4*)&g_unitZVector);
    }
    SetColliderPartListed(self, suspend == 0);
    ListWalker parts(&self->parts);
    s32 part = parts.Next();
    while (part != 0) {
        SetColliderPartListed((FleeingCritter*)part, suspend == 0);
        part = parts.Next();
    }
    self->desc02()->setVelocity(self, &g_zeroVector);
    self->desc02()->setSpin(self, &g_zeroVector);
}

// Switches the critter to a new state (nothing if unchanged): leaving the hiding place brings it
// out; idle lasts a random time between idleTimeMin and idleTimeMax, wandering heads for a random
// point within wanderRadius for 3 to 5 s, fleeing heads for a chosen hiding place for up to 10 s,
// caught plays its sound and drops its coins (DropRewardPickups) before it leaves the world, and
// hidden suspends it for 3 to 15 s.
void SetFleeingCritterState(FleeingCritter* self, s32 state)
{
    Vec4 offset;
    if (self->state == state) {
        return;
    }
    if (self->state == CRITTER_STATE_HIDDEN) {
        SetFleeingCritterHidden(self, 0);
        self->hidingPlace = 0;
    }
    self->companionObject->visibilityMask = 14;
    self->stateEndTime = g_gameClock.time;
    switch (state) {
    case CRITTER_STATE_IDLE:
        self->stateEndTime = self->stateEndTime + RandomFloatInRange(self->idleTimeMin, self->idleTimeMax);
        self->frame = 0;
        Vu0::Q(self->frameAdvancePos) = Vu0::Q(self->worldPos);
        break;
    case CRITTER_STATE_WANDER: {
        f32 angle = RandomFloatInRange(0.0f, TWO_PI);
        f32 radius = RandomFloatInRange(0.0f, self->wanderRadius);
        ComputePolarOffset((Vec3*)&offset, angle, radius, 0.0f);
        Vu0::Q(self->wanderPoint) = Vu0::Add(Vu0::Q(self->initialPos), Vu0::Q(offset));
        self->frame = 0;
        self->stateEndTime = self->stateEndTime + RandomFloatInRange(3.0f, 5.0f);
        break;
    }
    case CRITTER_STATE_FLEE:
        ChooseFleeingCritterHidingPlace(self);
        self->stateEndTime = self->stateEndTime + 10.0f;
        self->frame = 0;
        break;
    case CRITTER_STATE_CAUGHT:
        StartSoundEffect(CRITTER_SOUND_CAUGHT, 0, 0, &self->worldPos, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        DropRewardPickups(&g_assistController, &self->worldPos, self->coinDropCount, self->coinDropKeepsCountdowns);
        self->desc->removeFromParent(self);
        break;
    case CRITTER_STATE_HIDDEN:
        SetFleeingCritterHidden(self, 1);
        self->stateEndTime = self->stateEndTime + RandomFloatInRange(3.0f, 15.0f);
        break;
    }
    self->state = state;
    self->stateStartTime = g_gameClock.time;
}

// Registers the hiding place and appends it to the world's hiding places.
void RegisterHidingPlace(BaseObject* self)
{
    RegisterObject(self);
    AppendToList(&self->world->hidingPlaces, self);
}

// Unregisters the hiding place and removes it from the world's hiding places.
void UnregisterHidingPlace(BaseObject* self)
{
    UnregisterObject(self);
    RemoveFromList(&self->world->hidingPlaces, self);
}

// Initializes the object with both ids at 0x34 and 0x38 unset (-1).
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
        ComputeGridBlendWeights(self, record->weights, x, y, z);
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
    self->nodeCount = self->loadedNodeCount = ReadBufferedS16(in);
    self->nodes = (AimPlaneNode*)AllocateZeroedFrontMemory(self->nodeCount * sizeof(AimPlaneNode));
    self->leaves = (AimPlaneEdge*)AllocateZeroedFrontMemory(self->nodeCount * sizeof(AimPlaneEdge));
    for (s32 n = 0; n < self->nodeCount; n++) {
        AimPlaneNode* node = &self->nodes[n];
        AimPlaneEdge* leaf = &self->leaves[n];
        s32 face = ReadBufferedS16(in);
        s32 behind = ReadBufferedS16(in);
        s32 front = ReadBufferedS16(in);
        node->face = (u8*)self->mesh.faces + (face << 5);
        if (behind > 0) {
            behind--;
            node->behind = &self->nodes[behind];
        } else if (behind < 0) {
            behind = ~behind;
            leaf->behindCell = self->cells + (behind << 4);
        }
        if (front > 0) {
            front--;
            node->front = &self->nodes[front];
        } else if (front < 0) {
            front = ~front;
            leaf->frontCell = self->cells + (front << 4);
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
    self->rootObject = (Collider*)FindNearestObjectById(self->world, self->rootObjectId, self);
    if (self->rootObject == 0) return;
    self->sampledObject = (PlacedObject*)FindDescendantById(self->world, self->sampledObjectId, self->rootObject);
    if (self->sampledObject == 0) return;
    // Combine the 24 slot animations into one blend.
    for (i = 0; i < AIM_BLEND_SLOT_COUNT; i++) {
        GridBlendSlot* blendSlot = &self->slots[i];
        SlotObject* slotObject = (SlotObject*)FindDescendantById(self->world, blendSlot->id, self->rootObject);
        blendSlot->object = slotObject;
        if (slotObject != 0) slotObject->vtbl[7](slotObject);
    }
    FillBlendItemKeyRanges(sizeof(GridBlendSlot), AIM_BLEND_SLOT_COUNT, (u8*)self->slots, offsetof(GridBlendSlot, keyRanges), 2, g_aimBlendGridMarkers);
    BuildCombinedBlendAnimation(self->rootObject, sizeof(GridBlendSlot), AIM_BLEND_SLOT_COUNT, (u8*)self->slots, 1, g_aimBlendGridRangeOffsets, g_aimBlendGridRangeCounts, (BlendAnimation**)&self->blendAnimation);
    if (self->blendAnimation->key == 0) self->blendAnimation->key = 1;
    void* flaggedObject = FindDescendantById(self->world, 0x36, self->rootObject);
    if (flaggedObject != 0) SetBlendRotationsComposed(self->blendAnimation, flaggedObject);
    // Sample the blend at the grid's own point, and at its second point when it has one.
    f32 weights[AIM_BLEND_SLOT_COUNT];
    ComputeGridBlendWeights(self, weights, self->blendX, self->blendY, self->blendZ);
    GridBlendSlot* slot = self->slots;
    f32* weight = weights;
    for (i = 0; i < AIM_BLEND_SLOT_COUNT; i++, slot++) slot->weight = *weight++;
    SetBlendItemWeights(self->blendAnimation, sizeof(GridBlendSlot), AIM_BLEND_SLOT_COUNT, self->slots);
    SampleAnimationFrameChain(self->blendAnimation, self->blendAnimation->sequences->ranges[1].start, 0.0f, self->sampledObject, self->rootObject, 1,
                  (Vec4*)&self->blendPoint, 0, 0, 0);
    self->sampleTime = self->blendAnimation->sequences->ranges[1].start;
    if (self->hasSecondVector != 0) {
        ComputeGridBlendWeights(self, weights, self->secondBlendX, self->secondBlendY, self->secondBlendZ);
        slot = self->slots;
        weight = weights;
        for (i = 0; i < AIM_BLEND_SLOT_COUNT; i++, slot++) slot->weight = *weight++;
        SetBlendItemWeights(self->blendAnimation, sizeof(GridBlendSlot), AIM_BLEND_SLOT_COUNT, self->slots);
        SampleAnimationFrameChain(self->blendAnimation, self->blendAnimation->sequences->ranges[1].start, 0.0f, self->sampledObject, self->rootObject, 1,
                      (Vec4*)&self->originPoint, 0, 0, 0);
    } else {
        self->originPoint = self->blendPoint;
    }
    self->started = 1;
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
        Vec4* gridPoints = self->mesh.verts;
        Vu0::Q(side1) = Vu0::Sub(Vu0::Q(gridPoints[face[1]]), Vu0::Q(gridPoints[face[0]]));
        Vu0::Q(side2) = Vu0::Sub(Vu0::Q(gridPoints[face[2]]), Vu0::Q(gridPoints[face[0]]));
        Vu0::Q(normal) = Vu0::Cross(Vu0::Q(side1), Vu0::Q(side2));
        Vu0::Q(normal) = Vu0::DivX(Vu0::Q(normal), Vu0::Length(Vu0::Q(normal)));
        f32 pointDist = Vu0::ToFloat(Vu0::Dot(Vu0::Q(*point), Vu0::Q(normal)));
        f32 faceDist = Vu0::ToFloat(Vu0::Dot(Vu0::Q(gridPoints[face[0]]), Vu0::Q(normal)));
        f32 cornerDist = Vu0::ToFloat(Vu0::Dot(Vu0::Q(gridPoints[cell->corner[i]]), Vu0::Q(normal)));
        weight[i] = (pointDist - faceDist) / (cornerDist - faceDist);
    }
    // Sum the corners' records by those weights into each slot's weight.
    for (slot = 0; slot < AIM_BLEND_SLOT_COUNT; slot++) {
        self->slots[slot].weight = 0.0f;
    }
    for (i = 0; i < 4; i++) {
        f32 w = weight[i];
        f32* record = self->pointRecords[cell->corner[i]].weights;
        for (slot = 0; slot < AIM_BLEND_SLOT_COUNT; slot++) {
            self->slots[slot].weight += record[slot] * w;
        }
    }
    SetBlendItemWeights(self->blendAnimation, sizeof(GridBlendSlot), AIM_BLEND_SLOT_COUNT, self->slots);
}

// Computes the 24 blend weights for a grid coordinate (x in -1 to 1, left to right; y in 0 to 1,
// low to high; z in 0 to 3, the four levels): the products of the weights along each axis, linear
// between neighboring grid lines, written in the order of the slots.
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
    // Slot i = 8 * xSide + 4 * ySide + level.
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
    ComputeObjectFrameAtTime(self->rootObject, 0, t, &rootPos, &rootRot, 0, 0);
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
// the child on the side of the node's plane the point is on; a point on the plane tries the front
// first, then the back. Gives the cell found, or 0 when the side it ends on has no cell (outside
// the grid).
u8* FindPlaneTreeLeafAtPoint(AimBlendGrid* self, AimPlaneNode* node, Vec4* point)
{
    if (node == 0) {
        node = self->nodes;
    }
    for (;;) {
        TreePlane* plane = (TreePlane*)node->face;
        f32 d = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(*point), Vu0::Q(plane->normal))) - plane->dist;
        if (d < -AIM_PLANE_EPSILON) {
            if (node->behind == 0) {
                return self->leaves[node - self->nodes].behindCell;
            }
            node = node->behind;
        } else if (d > AIM_PLANE_EPSILON) {
            if (node->front == 0) {
                return self->leaves[node - self->nodes].frontCell;
            }
            node = node->front;
        } else {
            // On the plane: the front first, then the back.
            u8* cell;
            if (node->front == 0) {
                cell = self->leaves[node - self->nodes].frontCell;
            } else {
                cell = FindPlaneTreeLeafAtPoint(self, node->front, point);
            }
            if (cell != 0) {
                return cell;
            }
            if (node->behind == 0) {
                return self->leaves[node - self->nodes].behindCell;
            }
            node = node->behind;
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
        Vu0::Q(point) = Vu0::MulXSum(Vu0::Q(self->originPoint), Vu0::Scalar(1.0f - t), Vu0::Q(*target), Vu0::Scalar(t));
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
        Vu0::Q(best) = Vu0::Q(self->blendPoint);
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
