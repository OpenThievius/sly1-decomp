// SPDX-License-Identifier: CC0-1.0
// From 0x198980 to 0x19A148: the object sets (class 0x2C) and the flagged object sets built on
// them (class 0x2D), the state walker objects and groups (classes 0x5C and 0x5D), the clue
// bottles (class 0x2E, object sets too), and three of the button codes (pad_input.cpp) with the
// game-progress queries beside them: every clue bottle found (CollectAllClueBottles), every
// vault reward (SetVaultRewards), whether the last vault stays locked (IsLastVaultLocked) and
// every episode visited (MarkEpisodeVisited, UnlockAllLevels). It has no .rodata; its .data
// (0x26A910 to 0x26A9E0) is the globals below, all initialized.
// Evidence: its start is the range's (swamp_skiff.cpp ends there, its .data at 0x26A908).
// Its .data starts on 16, 8 bytes after swamp_skiff.cpp's ends, and of the globals from there
// on only g_clueBottleEffectParams (a CollectFlightParams, aligned to 16: effect.h) asks for
// more than 8: the object sets' two floats built as a unit of their own give a .data aligned to
// 4 (objdump -h: 2**2), which would start at 0x26A908. So the object sets' globals, the state
// walkers' links and the clue bottles' data up to g_clueBottleEffectParams are one unit's .data,
// and the code that reads them, from UpdateObjectSet (0x198BD8) to CollectClueBottle
// (0x1999D0), one file: the state walker objects and groups lie between the object sets and the
// clue bottles in the code and the data alike.
// Choice: its end, the cut from vault.cpp, is by role (2026-12-13). The functions from 0x199AF0
// (after CollectClueBottle) to 0x19A1E0 (StartVault, the first reader of the vault's .data) read
// no .rodata or .data of either file, and the vault's .rodata starts on 16 at its first jump
// table whichever file comes before it, so the cut could be at any function start in that range;
// it is at 0x19A148, where the vault's methods begin, keeping the button codes with the clue
// bottles and the episode flags the state walker groups follow.
// Its name is ours, after its first family, the object sets and the classes built on them (the
// clue bottles among them).
#include "common.h"
#include "class_id.h"
#include "game_clock.h"
#include "switched_collider.h"
#include "object_set.h"
#include "state_walker_object.h"
#include "state_walker_group.h"
#include "effect_spawner.h"
#include "aim_blend_grid.h"
#include "effect.h"
#include "globals.h"
#include "object_message.h"
#include "attachment.h"
#include "object_event.h"
#include "object_link.h"
#include "screen_element.h"
#include "scaled_transform.h"
#include "object_finder.h"
#include "list_walk.h"
#include "memory_card.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/effect.h"
#include "functions/effect_spawner.h"
#include "functions/signal_repeater.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/object_set.h"
#include "functions/camera_zone.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/step_sequence.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/math_helpers.h"
#include "functions/sound_system.h"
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

#define STATE_WALKER_GROUP_MAX 8

#define SEQUENCE_FIRST_BOTTLE 0x348
#define SEQUENCE_LAST_BOTTLE 0x34A
#define SOUND_LAST_BOTTLE_RECORDED 0x6A
#define SOUND_LAST_BOTTLE_COLLECTED 0x21

extern FlagTable g_flagTable;   // signal_repeater.cpp defines it as two byte arrays
extern s32 g_memoryChecksumFailed;

Mat4A MultiplyMatrices(const Mat4A& a, const Mat4A& b);

// The file's .data. g_objectSetPushSpeed and g_objectSetLiftSpeed are read by the VU0 function
// UpdateObjectSet, g_clueBottleReachRadius by UpdateClueBottle.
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
    FindOrBuildMemberGroup((void**)&self->memberGroup, self);
    ListWalk frame(&self->children);
    BaseObject* child = (BaseObject*)frame.First();
    while (child != NULL) {
        if (child->desc->flags & CLASS_FLAG_ANIMATION) {
            s32 count = self->foundCount;
            self->found[count] = child;
            self->foundCount = count + 1;
            StartAndDetachObject(child);
        }
        child = (BaseObject*)frame.Next();
    }
}

// After loading: adds the object each stored key names (AddObjectSetKey) to the found list.
void PostLoadObjectSet(ObjectSet* self)
{
    s32 i;

    PostLoadPlacedObject(self);
    for (i = 0; i < self->keyCount; i++) {
        void* member = FindNearestObjectById(self->world, self->keys[i], self);
        if (member != NULL) {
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
    if (active == NULL) {
        return;
    }
    if (((SlotTest*)self->desc)[OBJECT_SET_SLOT_ACTIVATION_STATE](self) != OBJECT_SET_ACTIVE) {
        return;
    }
    SwitchedColliderData* data = &active->data;
    if (data->pickupReachActive == 0) {
        return;
    }
    if (data->pickupReachObject == NULL) {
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
    self->desc->reparent(self, NULL);
    Vu0::Q(velocity) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(data->pickupReachObject->worldPos));
    velocity.z = 0.0f;
    u128 reacherVelocity = Vu0::Q(data->pickupReachObject->velocity);
    u128 pushSpeed = Vu0::ScalarAt(g_objectSetPushSpeed);
    Vu0::Q(velocity) = Vu0::MulAddX2(reacherVelocity, Vu0::NormalizeOr(Vu0::Q(velocity), Vu0::Q(g_zeroVector)), pushSpeed, Vu0::Q(g_unitZVector), Vu0::ScalarAt(g_objectSetLiftSpeed));
    self->desc02()->setVelocity(self, &velocity);
    ((SlotFn*)self->desc)[OBJECT_SET_SLOT_COLLECT](self);
}

// Collects an object set: calls its removeFromParent method (descriptor word 7), starts each
// member's seeked animation (last first), notifies the member
// group and sends script event SCRIPT_EVENT_ACTIVATED.
void CollectObjectSet(ObjectSet* self)
{
    ((SlotFn*)self->desc)[7](self);
    s32 i = self->foundCount;
    for (i--; i >= 0; i--) {
        FindOrCreateSeekedAnimationPlayer(self->found[i], NULL, 1, 0, 0.0f, 1.0f);
    }
    ((SlotFn*)self->desc)[OBJECT_SET_SLOT_NOTIFY_TARGET](self);
    TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
}

// The object set's notify-target method: tells the set's member group (message kind 1, naming the
// set) that it was collected.
void NotifyObjectSetTarget(ObjectSet* self)
{
    BaseObject* group = self->memberGroup;
    if (group != NULL) {
        SlotMessage msg;
        msg.kind = 1;
        msg.owner = self;
        group->desc->receiveMessage(group, &msg);
    }
}

// The object set's activation-state method: OBJECT_SET_DETACHED when the set is not attached, else
// ACTIVE or INACTIVE.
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
// (its removeListener method) and notes that it ended.
void HandleObjectSetNotification(ObjectSet* self, s32 msg, ObjectNotice* message)
{
    HandlePlacedObjectNotification(self, msg, message);
    if (msg == OBJECT_NOTIFY_ANIMATION_ENDED) {
        for (s32 i = 0; i < self->foundCount; i++) {
            if (((AnimationPlayer*)message)->anim == self->found[i]) {
                self->memberAnimationEnded[i] = 1;
            }
        }
        Player* player = g_player;
        if (player != NULL) {
            if ((void*)message == player->stateAnimPlayer) {
                player->desc->removeListener(player, self);
                self->playerAnimationEnded = 1;
            }
        }
    }
}

// The contact filter: an object set ignores agents and explosives, and nothing else.
s32 TestObjectSetIgnoresContact(ObjectSet* self, void* other)
{
    if (IsObjectOfKind((BaseObject*)other, CLASS_AGENT) != 0 || IsObjectOfKind((BaseObject*)other, CLASS_EXPLOSIVE) != 0) {
        return 1;
    }
    return 0;
}

// On contact: latches the touch (read by UpdateObjectSet next frame) when the other end of the
// contact pair is part of the active collider's pickup reach object.
void LatchObjectSetContact(ObjectSet* self, BodyContact* contact, s32 side)
{
    SwitchedColliderData* data = GetActiveSwitchedColliderData();
    if (data->pickupReachObject == NULL) return;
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
// all heading to STATE_WALKER_GROUP_KEY_OPEN_ALL when the current episode has the group's flag bit
// (MarkEpisodeVisited sets bits 1 to 4), else to STATE_WALKER_GROUP_KEY_LOCKED.
void StartStateWalkerGroup(StateWalkerGroup* self)
{
    StartPlacedObject(self);
    self->objectCount = GatherObjectsOfClass(self->world, OBJECT_SEARCH_DESCENDANTS, CLASS_STATE_WALKER_OBJECT, self, STATE_WALKER_GROUP_MAX, self->objects);
    s32 i;
    StateWalkerObject* object;
    for (i = 0; i < self->idCount; i++) {
        object = (StateWalkerObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST, self->ids[i], self);
        if (object != NULL) {
            u32 count = self->objectCount;
            if (count < STATE_WALKER_GROUP_MAX) {
                self->objects[count] = (StateWalkerObject*)object;
                self->objectCount = count + 1;
            }
        }
    }
    s32 startKey = (g_currentEpisode->flags & self->flagMask) ? STATE_WALKER_GROUP_KEY_OPEN_ALL : STATE_WALKER_GROUP_KEY_LOCKED;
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
    if (g_player != NULL) {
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
    self->keyframes = (BaseObject**)AllocateFrontMemory((CLUE_BOTTLE_KEYFRAME_END - CLUE_BOTTLE_KEYFRAME_FIRST) * sizeof(void*));
    while (id < CLUE_BOTTLE_KEYFRAME_END) {
        BaseObject* keyframe = FindFirstObjectById(self->world, OBJECT_SEARCH_DESCENDANTS, id, self);
        if (keyframe == NULL) {
            break;
        }
        s32 count = self->keyframeCount;
        id++;
        self->keyframes[count] = keyframe;
        self->keyframeCount = count + 1;
        StartAndDetachObject(keyframe);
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

// The clue bottle's update method: the object set's update, and with
// VAULT_REWARD_CLUE_BOTTLE_MAGNET (a reward no code gives) a bottle within g_clueBottleReachRadius
// of the pickup reach is collected unless it is moving away from the reacher faster than 50, as
// Coin Magnet takes coins.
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
    if (target == NULL) {
        return;
    }
    u128 gap = Vu0::Sub(*(const u128*)&target->worldPos, Vu0::Q(self->worldPos));
    if (g_clueBottleReachRadius * g_clueBottleReachRadius < Vu0::ToFloatMoved(Vu0::Dot(gap, gap))) {
        return;
    }
    // The bottle's motion relative to the reacher, along the direction away from it.
    ComputeObjectMotionInFrame(target, NULL, &target->worldPos, &targetMotion, NULL, NULL, NULL);
    ComputeObjectMotionInFrame(self, NULL, &self->worldPos, &bottleMotion, NULL, NULL, NULL);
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
    if (((g_saveData->optionFlags ^ GAME_OPTION_FIRST_BOTTLE_SCENE_PLAYED) & GAME_OPTION_FIRST_BOTTLE_SCENE_PLAYED) != 0) {
        if (found > 0) {
            sequenceId = SEQUENCE_FIRST_BOTTLE;
            onceFlag = GAME_OPTION_FIRST_BOTTLE_SCENE_PLAYED;
        }
    } else if ((g_saveData->optionFlags & GAME_OPTION_LAST_BOTTLE_SCENE_PLAYED) == 0 && found >= g_currentWorld->clueBottleCount) {
        sequenceId = SEQUENCE_LAST_BOTTLE;
        onceFlag = GAME_OPTION_LAST_BOTTLE_SCENE_PLAYED;
    }
    if (found >= g_currentWorld->clueBottleCount) {
        StartSoundEffect(SOUND_LAST_BOTTLE_RECORDED, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
    }
    g_saveData->optionFlags = g_saveData->optionFlags | onceFlag;
    StepSequence* scene = (StepSequence*)FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_DESCENDANTS, sequenceId, NULL);
    if (scene != NULL) {
        TriggerStepSequence(scene);
    }
}

// The clue bottle's collect method (descriptor word OBJECT_SET_SLOT_COLLECT): collects a clue
// bottle: shows the bottle counter and starts the collect effect at the bottle's anchor (with its
// sound for the level's last bottle), which ends in RecordClueBottleFound, or records it at once
// when no effect is free; then collects the set.
void CollectClueBottle(ClueBottle* self)
{
    Quad16 effectPos;
    g_clueBottleCaption.vt->show(&g_clueBottleCaption);
    Effect* effect = CreateEffect(0x10, NULL);
    if (effect != NULL) {
        if (g_currentLevel->clueBottlesFound + 1 >= g_currentWorld->clueBottleCount) {
            StartSoundEffect(SOUND_LAST_BOTTLE_COLLECTED, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
        }
        effect->source = self;
        effect->params = &g_clueBottleEffectParams;
        TransformPointBetweenFrames(self, NULL, &((PlacedObject*)self->anchorObject)->pos, (Vec4*)&effectPos);
        effect->vt->init(effect, &effectPos, 1.0f, NULL);
        effect->object = (BaseObject*)self->anchorObject;
    } else {
        RecordClueBottleFound(self);
    }
    CollectObjectSet(self);
}

// Collects the clue bottle through its collect slot, 73 (a script function).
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
        FindOrCreateSeekedAnimationPlayer(self->found[i], NULL, 1, 0, 0.0f, 1.0f);
    }
    TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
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

// The clue bottle's pending-impulse method: the collider's pending impulse.
void ApplyClueBottlePendingImpulse(ClueBottle* self, s32 moved)
{
    ApplyColliderPendingImpulse(self, moved);
}

// A knock (OBJECT_EVENT_FLAG_KNOCK) shakes the bottle loose: its reparent method, with no new
// parent, and the collider anchors reset; then the event is handled, and a strike
// (OBJECT_EVENT_FLAG_STRIKE) collects it.
s32 HandleClueBottleObjectEvent(ClueBottle* self, ObjectEvent* event)
{
    if (event->eventFlags & OBJECT_EVENT_FLAG_KNOCK) {
        ((SlotFnInt)((void**)self->desc)[25])(self, 0);
        SetColliderAnchors(self, 0, NULL, 3, NULL);
    }
    HandleObjectEvent(self, event);
    if (event->eventFlags & OBJECT_EVENT_FLAG_STRIKE) {
        ((SlotFn)((void**)self->desc)[OBJECT_SET_SLOT_COLLECT])(self);
    }
    return 1;
}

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

// The clue bottle's transform method: its transform for the frame. The bottle turns about the
// vertical by its spin (kept upright when it has a parent), and bobs by stepping forward then back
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
    if (self->parent != NULL) {
        RotateMatrixUpright(&turned, NULL, &turned);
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
        TransformObject* keyframe = ((TransformObject**)self->keyframes)[index];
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
    s32 i = GatherObjectsOfClass(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD, CLASS_CLUE_BOTTLE, NULL, 0x100, bottles) - 1;
    // Walked from the last bottle back to the first.
    if (i >= 0) {
        BaseObject** slot = (BaseObject**)(i * 4 + (s32)bottles);
        do {
            MarkClueBottleFound((ClueBottle*)*slot);
            if ((*slot)->parent != NULL) {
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
