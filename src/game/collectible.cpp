// SPDX-License-Identifier: CC0-1.0
// The collectibles (class 0x2C) and the persistent collectibles built on them (class 0x2D), the
// key locks and their padlocks (classes 0x5D and 0x5C), the clue bottles (class 0x2E, collectibles
// too), and three of the button codes (pad_input.cpp) with the game-progress queries beside them:
// every clue bottle found (CollectAllClueBottles), every vault reward (SetVaultRewards), whether
// the last vault stays locked (IsLastVaultLocked) and every episode visited (MarkEpisodeVisited,
// UnlockAllLevels). Its data is the globals below, all initialized. Its name is ours, after its
// first family, the collectibles and the classes built on them (the clue bottles among them).
#include "common.h"
#include "class_id.h"
#include "game_clock.h"
#include "switched_collider.h"
#include "shapes.h"
#include "collectible.h"
#include "padlock.h"
#include "key_lock.h"
#include "placed_object.h"
#include "transform_object.h"
#include "base_object.h"
#include "animation.h"
#include "collider.h"
#include "effect.h"
#include "globals.h"
#include "world.h"
#include "object_message.h"
#include "attachment.h"
#include "object_event.h"
#include "object_link.h"
#include "screen_element.h"
#include "element_stack.h"
#include "scaled_transform.h"
#include "object_finder.h"
#include "list_walk.h"
#include "game_progress.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/effect.h"
#include "functions/effect_spawner.h"
#include "functions/signal_repeater.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/collectible.h"
#include "functions/camera_zone.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/step_sequence.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/math_helpers.h"
#include "functions/sound_system.h"
#include "functions/element_stack.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/screen_element_set.h"
#include "functions/world.h"
#include "functions/world_update.h"
#include "math_constants.h"

// A descriptor slot called by its index (the slots past class 0x01's, whose types the
// descriptors give differently).
typedef s32 (*SlotTest)(void* self);
typedef void (*SlotFn)(void* self);
typedef void (*SlotFnInt)(void* self, s32 a);

// The collectible's own descriptor slots: its activation state (GetCollectibleActivationState: 0 not
// attached, 1 active, 2 inactive), its collect (CollectCollectible) and the notice to its member
// group (NotifyCollectibleTarget).
enum CollectibleSlot {
    COLLECTIBLE_SLOT_ACTIVATION_STATE = 76,
    COLLECTIBLE_SLOT_COLLECT = 77,
    COLLECTIBLE_SLOT_NOTIFY_TARGET = 78,
};
enum CollectibleActivationState {
    COLLECTIBLE_DETACHED = 0,
    COLLECTIBLE_ACTIVE = 1,
    COLLECTIBLE_INACTIVE = 2,
};

// A clue bottle's keyframe objects (its bob), ids 0x318 up to 0x337, and its script event on
// collection.
#define CLUE_BOTTLE_KEYFRAME_FIRST 0x318
#define CLUE_BOTTLE_KEYFRAME_END 0x338

#define KEY_LOCK_MAX_PADLOCKS 8

#define SEQUENCE_FIRST_BOTTLE 0x348
#define SEQUENCE_LAST_BOTTLE 0x34A
#define SOUND_LAST_BOTTLE_RECORDED 0x6A
#define SOUND_LAST_BOTTLE_COLLECTED 0x21

Mat4A MultiplyMatrices(const Mat4A& a, const Mat4A& b);

// The file's data. g_collectiblePushSpeed and g_collectibleLiftSpeed are read by the VU0 function
// UpdateCollectible, g_clueBottleReachRadius by UpdateClueBottle.
f32 g_collectiblePushSpeed = 100.0f;
f32 g_collectibleLiftSpeed = 0.0f;
ObjectLink g_padlockLoadLinks[1] = { { 0x0, 0x22B, offsetof(Padlock, stateGraph) } };
ObjectLink g_padlockStartLinks[1] = { { 0x0, 0x22D, offsetof(Padlock, keyTarget) } };
ObjectLink g_keyLockLoadLinks[1] = { { 0x0, 0x22C, offsetof(KeyLock, graph) } };
ObjectLink g_clueBottleLinks[1] = { { 0x0, 0x339, offsetof(ClueBottle, anchorObject) } };
f32 g_clueBottleSpinRange[2] = { 0.8f, 1.2f };
f32 g_clueBottleBobJitterRange[2] = { 0.9f, 1.1f };
f32 g_clueBottleReachRadius = 300.0f;
CollectFlightParams g_clueBottleEffectParams = { { 0.85f, 0.75f, 100.0f, 0.0f, 1.0f, -3.0f, 0.0f, 0.0f, -1.0f, 2.0f, 0.0f, 0.0f, 1.0f, 3.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, -1.2f, 0.25f, 0.0f }, (void (*)(void*))RecordClueBottleFound };

// Initializes a collectible: the collider, and the collectible starts active.
void InitCollectible(Collectible* self)
{
    InitCollider(self);
    self->activated = 1;
}

// Loads a collectible: the collider and its member group, then gathers every child whose class
// carries CLASS_FLAG_ANIMATION into its member animations (found), starting and detaching each.
void LoadCollectible(Collectible* self, BufferedStream* stream)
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

// After loading: adds the object each stored key names (AddCollectibleKey) to the member animations.
void PostLoadCollectible(Collectible* self)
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

// Starts a collectible: the placed object, then each member animation (noting one that has a
// screen fade), and takes the collectible out of its parent when it is detached.
void StartCollectible(Collectible* self)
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
    if (((SlotTest*)self->desc)[COLLECTIBLE_SLOT_ACTIVATION_STATE](self) == COLLECTIBLE_DETACHED) {
        self->desc->removeFromParent(self);
    }
}

// Each frame: an active collectible the active collider's pickup reach touches (this frame by
// distance, or last frame by contact) is knocked loose: it flies off away from the collider and
// upward at the collider's velocity plus g_collectiblePushSpeed, and is collected.
void UpdateCollectible(Collectible* self, f32 dt)
{
    Vec4 velocity;
    UpdateCollider(self, dt);
    s32 touched = self->contactLatched;
    self->contactLatched = 0;
    SwitchedCollider* active = (SwitchedCollider*)GetActiveSwitchedCollider();
    if (active == NULL) {
        return;
    }
    if (((SlotTest*)self->desc)[COLLECTIBLE_SLOT_ACTIVATION_STATE](self) != COLLECTIBLE_ACTIVE) {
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
    u128 pushSpeed = Vu0::ScalarAt(g_collectiblePushSpeed);
    Vu0::Q(velocity) = Vu0::MulAddX2(reacherVelocity, Vu0::NormalizeOr(Vu0::Q(velocity), Vu0::Q(g_zeroVector)), pushSpeed, Vu0::Q(g_unitZVector), Vu0::ScalarAt(g_collectibleLiftSpeed));
    self->desc02()->setVelocity(self, &velocity);
    ((SlotFn*)self->desc)[COLLECTIBLE_SLOT_COLLECT](self);
}

// Collects a collectible: calls its removeFromParent method (descriptor word 7), starts each
// member's seeked animation (last first), notifies the member
// group and sends script event SCRIPT_EVENT_ACTIVATED.
void CollectCollectible(Collectible* self)
{
    ((SlotFn*)self->desc)[7](self);
    s32 i = self->foundCount;
    for (i--; i >= 0; i--) {
        FindOrCreateSeekedAnimationPlayer(self->found[i], NULL, 1, 0, 0.0f, 1.0f);
    }
    ((SlotFn*)self->desc)[COLLECTIBLE_SLOT_NOTIFY_TARGET](self);
    TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
}

// The collectible's notify-target method: tells its member group (message kind 1, naming the
// collectible) that it was collected.
void NotifyCollectibleTarget(Collectible* self)
{
    BaseObject* group = self->memberGroup;
    if (group != NULL) {
        SlotMessage msg;
        msg.kind = 1;
        msg.owner = self;
        group->desc->receiveMessage(group, &msg);
    }
}

// The collectible's activation-state method: COLLECTIBLE_DETACHED when the collectible is not
// attached, else ACTIVE or INACTIVE.
s32 GetCollectibleActivationState(Collectible* self)
{
    if (IsObjectAttached(self)) {
        return (self->activated != 0) ? COLLECTIBLE_ACTIVE : COLLECTIBLE_INACTIVE;
    }
    return COLLECTIBLE_DETACHED;
}

// Appends a member animation's id to the collectible's keys (resolved by PostLoadCollectible).
void AddCollectibleKey(Collectible* self, s32 key)
{
    self->keys[self->keyCount++] = key;
}

// Passes the notification on. When an animation ends it marks the members the message names, and
// when the message is the player's state animation player it stops listening to the player
// (its removeListener method) and notes that it ended.
void HandleCollectibleNotification(Collectible* self, s32 msg, ObjectNotice* message)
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

// The contact filter: a collectible ignores agents and explosives, and nothing else.
s32 TestCollectibleIgnoresContact(Collectible* self, BaseObject* other)
{
    if (IsObjectOfKind(other, CLASS_AGENT) != 0 || IsObjectOfKind(other, CLASS_EXPLOSIVE) != 0) {
        return 1;
    }
    return 0;
}

// On contact: latches the touch (read by UpdateCollectible next frame) when the other end of the
// contact pair is part of the active collider's pickup reach object.
void LatchCollectibleContact(Collectible* self, BodyContact* contact, s32 side)
{
    SwitchedColliderData* data = GetActiveSwitchedColliderData();
    if (data->pickupReachObject == NULL) return;
    if (IsObjectDescendantOf(contact->end[1 - side].part, data->pickupReachObject) != 0) {
        self->contactLatched = 1;
    }
}

// Initializes a persistent collectible: the collectible, and a free bit of the flag table for it.
void InitPersistentCollectible(PersistentCollectible* self)
{
    InitCollectible(self);
    self->flagIndex = TakeFlagTableIndex(&g_flagTable);
}

// Copies the collider but keeps this collectible's own flag index.
void CopyPersistentCollectible(PersistentCollectible* self, PersistentCollectible* src)
{
    s32 flagIndex = self->flagIndex;
    CopyCollider(self, src);
    self->flagIndex = flagIndex;
}

// The collectible's activation state, but an active persistent collectible whose flag bit is set
// (collected already) counts as detached, so it is never collected twice.
s32 GetPersistentCollectibleActivationState(PersistentCollectible* self)
{
    s32 state = GetCollectibleActivationState(self);
    if (state == COLLECTIBLE_ACTIVE) {
        state = TestFlagTableBit(&g_flagTable, self->flagIndex) ? COLLECTIBLE_DETACHED : state;
    }
    return state;
}

// Collects a persistent collectible, setting its flag bit so it stays collected.
void CollectPersistentCollectible(PersistentCollectible* self)
{
    SetFlagTableBit(&g_flagTable, self->flagIndex);
    CollectCollectible(self);
}

// Loads a padlock: the placed object, and its load link (its state graph).
void LoadPadlock(Padlock* self, BufferedStream* stream)
{
    LoadPlacedObject(self, stream);
    ResolveObjectLinks(self, 1, g_padlockLoadLinks);
}

// Starts a padlock: the placed object, and its start link (keyTarget, where the key scene's key
// effects fly).
void StartPadlock(Padlock* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 1, g_padlockStartLinks);
}

// Loads a key lock: the placed object, and its load link (its state graph).
void LoadKeyLock(KeyLock* self, BufferedStream* stream)
{
    LoadPlacedObject(self, stream);
    ResolveObjectLinks(self, 1, g_keyLockLoadLinks);
}

// Starts a key lock: gathers its padlocks (those under it, then those its ids name, up to
// KEY_LOCK_MAX_PADLOCKS) and starts a state walker for each and for itself, all heading to
// KEY_LOCK_OPEN_ALL when the current episode has the lock's flag bit (set by the key scene once
// every key is found; MarkEpisodeVisited sets bits 1 to 4), else to KEY_LOCK_LOCKED.
void StartKeyLock(KeyLock* self)
{
    StartPlacedObject(self);
    self->objectCount = GatherObjectsOfClass(self->world, OBJECT_SEARCH_DESCENDANTS, CLASS_PADLOCK, self, KEY_LOCK_MAX_PADLOCKS, self->objects);
    s32 i;
    Padlock* object;
    for (i = 0; i < self->idCount; i++) {
        object = (Padlock*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST, self->ids[i], self);
        if (object != NULL) {
            u32 count = self->objectCount;
            if (count < KEY_LOCK_MAX_PADLOCKS) {
                self->objects[count] = (Padlock*)object;
                self->objectCount = count + 1;
            }
        }
    }
    s32 startKey = (g_currentEpisode->flags & self->flagMask) ? KEY_LOCK_OPEN_ALL : KEY_LOCK_LOCKED;
    for (i = 0; i < self->objectCount; i++) {
        object = self->objects[i];
        object->walker = CreateStateWalker(object->stateGraph, object, -1, 0);
        SetStateWalkerTarget(object->walker, startKey);
    }
    self->walker = CreateStateWalker(self->graph, self, -1, 0);
    SetStateWalkerTarget(self->walker, startKey);
}

// Sets the episode flag the key lock follows: bit number bit + 1.
void SetKeyLockMaskBit(KeyLock* self, u32 bit)
{
    self->flagMask = 1 << (bit + 1);
}

// Appends the id of a padlock to the key lock (at most KEY_LOCK_MAX_PADLOCKS).
void AddKeyLockId(KeyLock* self, void* id)
{
    u32 count = self->idCount;
    if (count < KEY_LOCK_MAX_PADLOCKS) {
        self->ids[count] = (s32)id;
        self->idCount = count + 1;
    }
}

// Asks the player, if there is one, to try the key lock (QueuePlayerWalkerActivation).
void QueueWalkerActivationOnPlayer(KeyLock* group)
{
    if (g_player != NULL) {
        QueuePlayerWalkerActivation(g_player, group);
    }
}

// Initializes a clue bottle: the collectible, and the next number among the level's bottles.
void InitClueBottle(ClueBottle* self)
{
    InitCollectible(self);
    self->bottleNumber = self->world->clueBottleCount++;
}

// Loads a clue bottle: the collectible and its link, then gathers its bob keyframes, the objects
// CLUE_BOTTLE_KEYFRAME_FIRST onward up to the first missing one, starting each.
void LoadClueBottle(ClueBottle* self, BufferedStream* stream)
{
    LoadCollectible(self, stream);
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
    StartCollectible(self);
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

// The clue bottle's update method: the collectible's update, and with
// VAULT_REWARD_CLUE_BOTTLE_MAGNET (a reward no code gives) a bottle within g_clueBottleReachRadius
// of the pickup reach is collected unless it is moving away from the reacher faster than 50, as
// Coin Magnet takes coins.
void UpdateClueBottle(ClueBottle* self, f32 dt)
{
    Vec4 targetMotion;
    Vec4 bottleMotion;
    UpdateCollectible(self, dt);
    if ((GetUsableVaultRewards() & VAULT_REWARD_CLUE_BOTTLE_MAGNET) == 0) {
        return;
    }
    if (((SlotTest*)self->desc)[COLLECTIBLE_SLOT_ACTIVATION_STATE](self) != COLLECTIBLE_ACTIVE) {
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
        ((SlotFn*)self->desc)[COLLECTIBLE_SLOT_COLLECT](self);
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

// The clue bottle's collect method (descriptor word COLLECTIBLE_SLOT_COLLECT): collects a clue
// bottle: shows the bottle counter and starts the collect effect at the bottle's anchor (with its
// sound for the level's last bottle), which ends in RecordClueBottleFound, or records it at once
// when no effect is free; then collects it as a collectible.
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
    CollectCollectible(self);
}

// Collects the clue bottle through its collect slot, 73 (a script function).
void CallCollectClueBottle(ClueBottle* self)
{
    ((SlotFn*)self->desc)[COLLECTIBLE_SLOT_COLLECT](self);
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
        ((SlotFn)((void**)self->desc)[COLLECTIBLE_SLOT_COLLECT])(self);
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
void SpinClueBottleTransform(ClueBottle* self, Camera* camera, void* transformIn)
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
    BuildPlacedObjectTransform(self, (ScaledTransform*)transformIn, &transform);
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
    ApplyPlacedObjectTransform(self, camera, &transform);
}

// The code ending in Up ("Collect All Clue Bottles in Current Level"): marks every clue bottle
// of the level found (up to 256, last first), turns off the holder a bottle sits in, then shows
// the bottle counter.
void CollectAllClueBottles(s32 arg)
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
void SetVaultRewards(s32 value)
{
    g_saveData->vaultRewards = value;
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
// 1 to 4 are the ones key locks follow, StartKeyLock).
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
void UnlockAllLevels(s32 arg)
{
    for (s32 i = 0; i < 6; i++) MarkEpisodeVisited(i);
    if (g_elementStack.resumeState == ELEMENT_STACK_HIDEOUT) ReloadLevel(0);
}
