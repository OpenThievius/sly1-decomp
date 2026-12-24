// SPDX-License-Identifier: CC0-1.0
// The collectibles (collectible.h), the clue bottles among them, the key locks with their padlocks
// (key_lock.h), and three of the button codes (pad_input.cpp): collect the level's clue bottles,
// give every vault reward, unlock every level.
#include "common.h"
#include "mul_rotation.h"
#include "class_id.h"
#include "game_clock.h"
#include "player.h"
#include "shapes.h"
#include "collectible.h"
#include "padlock.h"
#include "key_lock.h"
#include "placed_object.h"
#include "triggered_effect.h"
#include "base_object.h"
#include "animation.h"
#include "bit_array.h"
#include "collider.h"
#include "effect.h"
#include "world.h"
#include "object_message.h"
#include "pose_source.h"
#include "object_event.h"
#include "object_link.h"
#include "screen_element.h"
#include "element_stack.h"
#include "faded_transform.h"
#include "object_finder.h"
#include "list_walk.h"
#include "game_progress.h"
#include "effect_spawner.h"
#include "world_load_request.h"
#include "value_range.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/effect.h"
#include "functions/triggered_effect.h"
#include "functions/object_finder.h"
#include "functions/signal_repeater.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/collectible.h"
#include "functions/world_load.h"
#include "functions/placed_object.h"
#include "functions/animation.h"
#include "functions/object_class.h"
#include "functions/player.h"
#include "functions/step_sequence.h"
#include "functions/state_walker.h"
#include "functions/controllable.h"
#include "functions/math_helpers.h"
#include "functions/sound_system.h"
#include "functions/element_stack.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/screen_element.h"
#include "functions/world.h"
#include "functions/world_update.h"
#include "math_constants.h"
#include "level_data_ids.h"
#include "state_walker.h"
#include "sound_effect.h"
#include "sound_effect_id.h"

// The most keyframes a clue bottle's bob has; their ids run from CLUE_BOTTLE_KEYFRAME_FIRST on.
#define CLUE_BOTTLE_KEYFRAME_CAPACITY 32

// The magnet leaves a clue bottle alone that closes in on the player's reach object at this speed or faster.
#define CLUE_BOTTLE_MAGNET_CLOSING_SPEED 50.0f

// The most clue bottles the button code finds at once.
#define CLUE_BOTTLE_GATHER_CAPACITY 256

f32 g_collectiblePushSpeed = 100.0f;
f32 g_collectibleLiftSpeed = 0.0f;
ObjectLink g_padlockLoadLinks[] = { { 0, PADLOCK_GRAPH_ID, offsetof(Padlock, stateGraph) } };
ObjectLink g_padlockStartLinks[] = { { 0, PADLOCK_KEY_TARGET_ID, offsetof(Padlock, keyTarget) } };
ObjectLink g_keyLockLoadLinks[] = { { 0, KEY_LOCK_GRAPH_ID, offsetof(KeyLock, stateGraph) } };
ObjectLink g_clueBottleLinks[] = { { 0, CLUE_BOTTLE_FLYING_MODEL_ID, offsetof(ClueBottle, flyingModel) } };
ValueRange g_clueBottleSpinRange = { 0.8f, 1.2f };
ValueRange g_clueBottleBobJitterRange = { 0.9f, 1.1f };
f32 g_clueBottleMagnetRadius = 300.0f;
CollectFlightParams g_clueBottleEffectParams = {
    { 0.85f, 0.75f, 100.0f, 0.0f },
    { 1.0f, -3.0f, 0.0f, 0.0f },
    { -1.0f, 2.0f, 0.0f, 0.0f },
    { 1.0f, 3.0f, 0.0f, 0.0f },
    { 1.0f, 0.0f, 0.0f, 0.0f },
    { { 1.0f, -1.2f, 0.25f } },
    (void (*)(void*))RecordClueBottleFound
};

void InitCollectible(Collectible* self)
{
    InitCollider(self);
    self->activated = 1;
}

// Loads a collectible with its collect effect and the collect animations among its children.
// Bug: the capacity is not checked, here or in PostLoadCollectible, so with more than COLLECTIBLE_ANIMATION_CAPACITY
// collect animations they write past animations.
void LoadCollectible(Collectible* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    FindOrGroupTriggeredEffects(&self->collectEffect, self);
    ListWalk walk(&self->children);
    for (BaseObject* child = NextInList<BaseObject>(&walk); child; child = NextInList<BaseObject>(&walk)) {
        if (child->desc->flags & CLASS_FLAG_ANIMATION) {
            self->animations[self->animationCount++] = (Animation*)child;
            StartAndDetachObject(child);
        }
    }
}

// After loading: finds the collect animations named by id.
void PostLoadCollectible(Collectible* self)
{
    PostLoadPlacedObject(self);
    for (s32 i = 0; i < self->animationIdCount; i++) {
        BaseObject* animation = FindNearestObjectById(self->world, self->animationIds[i], self);
        if (animation) {
            self->animations[self->animationCount++] = (Animation*)animation;
        }
    }
}

// Starts a collectible and its collect animations; one that counts as detached leaves the world.
void StartCollectible(Collectible* self)
{
    StartPlacedObject(self);
    for (s32 i = 0; i < self->animationCount; i++) {
        Animation* animation = self->animations[i];
        if (HasAnimationScreenFade(animation)) {
            self->hasScreenFade = 1;
        }
        StartAndDetachObject(animation);
    }
    if (self->descriptor()->getActivationState(self) == COLLECTIBLE_DETACHED) {
        self->desc->removeFromParent(self);
    }
}

// Updates a collectible. An active one is collected once the player's reach object has touched it or it is within his
// reach. It is first given that object's velocity, with a push away from it and a lift.
void UpdateCollectible(Collectible* self, f32 dt)
{
    Vec4 velocity;
    UpdateCollider(self, dt);
    s32 touched = self->reachTouched;
    self->reachTouched = 0;
    Controllable* active = GetActiveControllable();
    if (!active) {
        return;
    }
    if (self->descriptor()->getActivationState(self) != COLLECTIBLE_ACTIVE) {
        return;
    }
    PickupCollector* collector = &active->collector;
    if (collector->pickupReachActive == 0 || !collector->pickupReachObject) {
        return;
    }
    if (touched == 0) {
        f32 reach = collector->pickupReachRadius + self->reachBonus;
        Vu0::Vec gap = Vu0::Sub(Vu0::Vec::Of(self->worldPos), Vu0::Vec::Of(collector->pickupReachObject->worldPos));
        if (reach * reach <= Vu0::ToFpuFloat(Vu0::Dot(gap, gap))) {
            return;
        }
    }
    // Its velocity: the reach object's, plus a push away from it along the ground and a lift.
    self->desc->reparent(self, NULL);
    Vu0::Q(velocity) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(collector->pickupReachObject->worldPos));
    velocity.z = 0.0f;
    u128 reacherVelocity = Vu0::Q(collector->pickupReachObject->velocity);
    u128 pushSpeed = Vu0::LoadScalar(g_collectiblePushSpeed);
    Vu0::Q(velocity) = Vu0::MulAddX2(reacherVelocity, Vu0::NormalizeOr(Vu0::Q(velocity), Vu0::Q(g_zeroVector)),
                                     pushSpeed, Vu0::Q(g_unitZVector), Vu0::LoadScalar(g_collectibleLiftSpeed));
    self->descriptor()->setVelocity(self, &velocity);
    self->descriptor()->collect(self);
}

// Plays its collect animations.
static inline void PlayCollectAnimations(Collectible* self)
{
    s32 i = self->animationCount;
    while (--i >= 0) {
        FindOrCreateSeekedAnimationPlayer(self->animations[i], NULL, ANIM_SEEK_RELATIVE, 0, 0.0f, 1.0f);
    }
}

// Collects a collectible: it leaves the world, playing its collect animations and effect.
void CollectCollectible(Collectible* self)
{
    self->desc->removeFromParent(self);
    PlayCollectAnimations(self);
    self->descriptor()->playCollectEffect(self);
    TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
}

// Plays the collect effect where the collectible is.
void PlayCollectEffect(Collectible* self)
{
    BaseObject* effect = self->collectEffect;
    if (effect) {
        ObjectMessage msg;
        msg.flags = SPAWN_MESSAGE_TARGET;
        msg.owner = self;
        effect->desc->receiveMessage(effect, &msg);
    }
}

// The activation-state method: returns a CollectibleActivationState.
s32 GetCollectibleActivationState(Collectible* self)
{
    if (IsObjectAttached(self)) {
        return self->activated ? COLLECTIBLE_ACTIVE : COLLECTIBLE_INACTIVE;
    }
    return COLLECTIBLE_DETACHED;
}

// Adds the id of a collect animation outside the collectible.
// Bug: the capacity is not checked, so with more than COLLECTIBLE_ANIMATION_ID_CAPACITY ids this writes past
// animationIds.
void AddCollectibleAnimationId(Collectible* self, s32 id)
{
    self->animationIds[self->animationIdCount++] = id;
}

// Notes which of its collect animations have ended. When the player's state animation ends it stops
// listening to him.
void HandleCollectibleNotification(Collectible* self, s32 kind, void* arg)
{
    HandlePlacedObjectNotification(self, kind, arg);
    if (kind == OBJECT_NOTIFY_ANIMATION_ENDED) {
        AnimationPlayer* ended = (AnimationPlayer*)arg;
        for (s32 i = 0; i < self->animationCount; i++) {
            if (ended->anim == self->animations[i]) {
                self->animationEnded[i] = 1;
            }
        }
        Player* player = g_player;
        if (player && ended == player->stateAnimPlayer) {
            player->desc->removeListener(player, self);
            self->playerAnimationEnded = 1;
        }
    }
}

// The contact filter: returns 1 for agents and explosives, which a collectible passes through.
s32 TestCollectibleIgnoresContact(Collectible* self, BaseObject* other)
{
    if (IsObjectOfKind(other, CLASS_AGENT) || IsObjectOfKind(other, CLASS_EXPLOSIVE)) {
        return 1;
    }
    return 0;
}

// The contact handler (end is its own end of the contact): notes a touch by the player's reach
// object, or a part of it, for the next update.
void HandleCollectibleContact(Collectible* self, BodyContact* contact, s32 end)
{
    PickupCollector* collector = GetActivePickupCollector();
    if (collector->pickupReachObject && IsObjectDescendantOf(contact->end[1 - end].part, collector->pickupReachObject)) {
        self->reachTouched = 1;
    }
}

void InitPersistentCollectible(PersistentCollectible* self)
{
    InitCollectible(self);
    self->flagIndex = TakeFlagTableIndex(&g_flagTable);
}

// Copies a persistent collectible; the copy keeps its own flag-table index.
void CopyPersistentCollectible(PersistentCollectible* self, PersistentCollectible* src)
{
    s32 flagIndex = self->flagIndex;
    CopyCollider(self, src);
    self->flagIndex = flagIndex;
}

// The activation-state method: one already collected counts as detached.
s32 GetPersistentCollectibleActivationState(PersistentCollectible* self)
{
    s32 state = GetCollectibleActivationState(self);
    if (state == COLLECTIBLE_ACTIVE && TestFlagTableBit(&g_flagTable, self->flagIndex)) {
        state = COLLECTIBLE_DETACHED;
    }
    return state;
}

void CollectPersistentCollectible(PersistentCollectible* self)
{
    SetFlagTableBit(&g_flagTable, self->flagIndex);
    CollectCollectible(self);
}

void LoadPadlock(Padlock* self, BufferedStream* stream)
{
    LoadPlacedObject(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_padlockLoadLinks), g_padlockLoadLinks);
}

void StartPadlock(Padlock* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_padlockStartLinks), g_padlockStartLinks);
}

void LoadKeyLock(KeyLock* self, BufferedStream* stream)
{
    LoadPlacedObject(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_keyLockLoadLinks), g_keyLockLoadLinks);
}

// Starts a key lock: gathers its padlocks and gives them and itself a state walker each, open when
// the lock was opened before, else locked.
void StartKeyLock(KeyLock* self)
{
    StartPlacedObject(self);
    self->padlockCount = GatherObjectsOfClass(self->world, OBJECT_SEARCH_DESCENDANTS, CLASS_PADLOCK, self,
                                              ARRAY_COUNT(self->padlocks), self->padlocks);
    Padlock* padlock;
    for (s32 i = 0; i < self->padlockIdCount; i++) {
        padlock = (Padlock*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST, self->padlockIds[i], self);
        if (padlock && self->padlockCount < ARRAY_COUNT(self->padlocks)) {
            self->padlocks[self->padlockCount++] = padlock;
        }
    }
    s32 startKey = (g_currentEpisode->flags & self->episodeFlag) ? KEY_LOCK_KEY_OPEN_ALL : KEY_LOCK_KEY_LOCKED;
    for (s32 i = 0; i < self->padlockCount; i++) {
        padlock = self->padlocks[i];
        padlock->walker = CreateStateWalker(padlock->stateGraph, padlock, STATE_WALKER_KEY_NONE, 0);
        SetStateWalkerTarget(padlock->walker, startKey);
    }
    self->walker = CreateStateWalker(self->stateGraph, self, STATE_WALKER_KEY_NONE, 0);
    SetStateWalkerTarget(self->walker, startKey);
}

// Sets which of the episode's key locks this is, from 0.
void SetKeyLockNumber(KeyLock* self, u32 number)
{
    self->episodeFlag = EPISODE_FLAG_KEY_LOCK(number);
}

// Adds the id of a padlock outside the key lock.
void AddKeyLockPadlockId(KeyLock* self, s32 id)
{
    if (self->padlockIdCount < ARRAY_COUNT(self->padlockIds)) {
        self->padlockIds[self->padlockIdCount++] = id;
    }
}

// Has the player try the key lock.
void TryKeyLock(KeyLock* self)
{
    if (g_player) {
        QueuePlayerKeyLock(g_player, self);
    }
}

// Whether the level's progress has a clue bottle marked as found, as a nonzero bit.
static inline s32 IsClueBottleMarked(LevelProgress* level, s32 number)
{
    return TestBit(level->clueBottleBits, number);
}

// Marks a clue bottle as found in the level's progress and counts it, once.
static inline void CountClueBottleFound(LevelProgress* level, s32 number)
{
    if (!IsClueBottleMarked(level, number)) {
        SetBit(level->clueBottleBits, number);
        level->clueBottlesFound++;
    }
}

// Undoes CountClueBottleFound.
static inline void ForgetClueBottle(LevelProgress* level, s32 number)
{
    if (IsClueBottleMarked(level, number)) {
        ClearBit(level->clueBottleBits, number);
        level->clueBottlesFound--;
    }
}

void InitClueBottle(ClueBottle* self)
{
    InitCollectible(self);
    self->bottleNumber = self->world->clueBottleCount++;
}

// Loads a clue bottle and gathers the keyframes of its bob: the objects under it from
// CLUE_BOTTLE_KEYFRAME_FIRST on, up to the first id missing.
void LoadClueBottle(ClueBottle* self, BufferedStream* stream)
{
    LoadCollectible(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_clueBottleLinks), g_clueBottleLinks);
    self->keyframes = (TransformObject**)AllocateFrontMemory(CLUE_BOTTLE_KEYFRAME_CAPACITY * sizeof(TransformObject*));
    for (s32 id = CLUE_BOTTLE_KEYFRAME_FIRST; id < CLUE_BOTTLE_KEYFRAME_FIRST + CLUE_BOTTLE_KEYFRAME_CAPACITY; id++) {
        TransformObject* keyframe = (TransformObject*)FindFirstObjectById(self->world, OBJECT_SEARCH_DESCENDANTS, id, self);
        if (!keyframe) {
            break;
        }
        self->keyframes[self->keyframeCount++] = keyframe;
        StartAndDetachObject(keyframe);
    }
}

// Copies a clue bottle; the copy keeps its own number.
void CopyClueBottle(ClueBottle* self, ClueBottle* src)
{
    s32 bottleNumber = self->bottleNumber;
    CopyCollider(self, src);
    self->bottleNumber = bottleNumber;
}

// Starts a clue bottle with a random spin and bob, out of the world when it was found before. Once
// the running code has failed its checksum, about one bottle in five disappears at the start and,
// if it was found, is lost again.
void StartClueBottle(ClueBottle* self)
{
    StartCollectible(self);
    self->spinAngle = RandomFloatInRange(-PI, PI);
    self->spinSpeed = g_clueBottleSpinRange.Random();
    if (RandomIntInRange(0, 1) != 0) {
        self->spinSpeed = -self->spinSpeed;
    }
    f32 jitter = g_clueBottleBobJitterRange.Random();
    self->halfCycle *= jitter;
    self->cycleTime = RandomFloatInRange(0.0f, 2.0f * self->halfCycle);

    if (IsClueBottleMarked(g_currentLevel, self->bottleNumber)) {
        self->desc->removeFromParent(self);
    }

    if (g_memoryChecksumFailed != 0 && RandomIntInRange(0, 100) < 20) {
        ForgetClueBottle(g_currentLevel, self->bottleNumber);
        self->desc->removeFromParent(self);
    }
}

// Updates a clue bottle. With the clue bottle magnet (a reward no vault gives) one near the player's
// reach object is collected at once, unless the two are already closing in on each other fast. Coin
// Magnet does the same for coins.
void UpdateClueBottle(ClueBottle* self, f32 dt)
{
    Vec4 targetMotion;
    Vec4 bottleMotion;
    UpdateCollectible(self, dt);
    if ((GetUsableVaultRewards() & VAULT_REWARD_CLUE_BOTTLE_MAGNET) == 0) {
        return;
    }
    if (self->descriptor()->getActivationState(self) != COLLECTIBLE_ACTIVE) {
        return;
    }
    PickupCollector* collector = GetActivePickupCollector();
    if (collector->pickupReachActive == 0) {
        return;
    }
    PlacedObject* target = collector->pickupReachObject;
    if (!target) {
        return;
    }
    u128 gap = Vu0::Sub(*(const u128*)&target->worldPos, Vu0::Q(self->worldPos));
    if (g_clueBottleMagnetRadius * g_clueBottleMagnetRadius < Vu0::ToFpuFloat(Vu0::Dot(gap, gap))) {
        return;
    }
    // The bottle's motion relative to the reach object, along the direction away from it.
    ComputeObjectMotionInFrame(target, NULL, &target->worldPos, &targetMotion, NULL, NULL, NULL);
    ComputeObjectMotionInFrame(self, NULL, &self->worldPos, &bottleMotion, NULL, NULL, NULL);
    u128 relativeMotion = Vu0::Sub(Vu0::Q(bottleMotion), Vu0::Q(targetMotion));
    u128 away = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(collector->pickupReachObject->worldPos));
    u128 awayDir = Vu0::NormalizeOr(away, Vu0::Q(g_zeroVector));
    if (Vu0::ToFloat(Vu0::Dot(relativeMotion, awayDir)) > -CLUE_BOTTLE_MAGNET_CLOSING_SPEED) {
        self->descriptor()->collect(self);
    }
}

// Records a clue bottle as found, when its flight to the counter ends. The first bottle of the game
// and the first complete set of a level each start a scene once.
void RecordClueBottleFound(ClueBottle* self)
{
    CountClueBottleFound(g_currentLevel, self->bottleNumber);
    s32 found = g_currentLevel->clueBottlesFound;
    s32 sequenceId = OBJECT_ID_NONE;
    s32 onceFlag = 0;
    if (!(g_saveData->flags & GAME_FLAG_FIRST_BOTTLE_SCENE_PLAYED)) {
        if (found > 0) {
            sequenceId = SEQUENCE_FIRST_BOTTLE;
            onceFlag = GAME_FLAG_FIRST_BOTTLE_SCENE_PLAYED;
        }
    } else if (!(g_saveData->flags & GAME_FLAG_LAST_BOTTLE_SCENE_PLAYED)
               && found >= g_currentWorld->clueBottleCount) {
        sequenceId = SEQUENCE_LAST_BOTTLE;
        onceFlag = GAME_FLAG_LAST_BOTTLE_SCENE_PLAYED;
    }
    if (found >= g_currentWorld->clueBottleCount) {
        PlaySoundEffect(SOUND_EFFECT_LAST_BOTTLE_RECORDED);
    }
    g_saveData->flags |= onceFlag;
    StepSequence* scene = (StepSequence*)FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_DESCENDANTS, sequenceId, NULL);
    if (scene) {
        TriggerStepSequence(scene);
    }
}

// Collects a clue bottle: its model flies to the bottle counter, where it is recorded, or it is
// recorded at once when no effect is free.
void CollectClueBottle(ClueBottle* self)
{
    Vec4 effectPos;
    g_clueBottleCaption.vt->show(&g_clueBottleCaption);
    Effect* effect = CreateEffect(EFFECT_KIND_COLLECT_FLIGHT, NULL);
    if (effect) {
        if (g_currentLevel->clueBottlesFound + 1 >= g_currentWorld->clueBottleCount) {
            PlaySoundEffect(SOUND_EFFECT_LAST_BOTTLE_COLLECTED);
        }
        effect->source = self;
        effect->params = &g_clueBottleEffectParams;
        TransformPointBetweenFrames(self, NULL, &self->flyingModel->pos, &effectPos);
        effect->vt->init(effect, &effectPos, 1.0f, NULL);
        effect->object = self->flyingModel;
    } else {
        RecordClueBottleFound(self);
    }
    CollectCollectible(self);
}

// Collects a clue bottle for a script.
void TakeClueBottle(ClueBottle* self)
{
    self->descriptor()->collect(self);
}

// Records a clue bottle as found without its flight to the counter (CollectAllClueBottles).
void MarkClueBottleFound(ClueBottle* self)
{
    self->desc->removeFromParent(self);
    CountClueBottleFound(g_currentLevel, self->bottleNumber);
    PlayCollectAnimations(self);
    TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
}

void GetClueBottleFound(ClueBottle* self, s32* found)
{
    *found = IsClueBottleMarked(g_currentLevel, self->bottleNumber) != 0;
}

void ApplyClueBottlePendingImpulse(ClueBottle* self, s32 parentMoved)
{
    ApplyColliderPendingImpulse(self, parentMoved);
}

// An attack on a clue bottle: a knock shakes it loose, a strike collects it.
s32 HandleClueBottleObjectEvent(ClueBottle* self, ObjectEvent* event)
{
    if (event->eventFlags & OBJECT_EVENT_FLAG_KNOCK) {
        self->desc->reparent(self, NULL);
        SetColliderAnchors(self, ANCHOR_FREE, NULL, ANCHOR_LOCKED, NULL);
    }
    HandleColliderObjectEvent(self, event);
    if (event->eventFlags & OBJECT_EVENT_FLAG_STRIKE) {
        self->descriptor()->collect(self);
    }
    return 1;
}

// Draws a clue bottle and its children. It turns about the vertical, upright when it has a parent, and
// bobs through its keyframes and back over each cycle.
void DrawClueBottleTree(ClueBottle* self, Camera* camera, FadedTransform* transformIn)
{
    Mat3 spin;
    Mat3 turned;
    FadedTransform transform;
    if (self->flags & PLACED_FLAG_HIDDEN) {
        return;
    }
    self->spinAngle += self->spinSpeed * g_gameClock.dt;
    BuildAxisAngleMatrix(&g_unitZVector, self->spinAngle, &spin);
    turned = MulRotation(self->worldRot, spin);
    if (self->parent) {
        RotateMatrixUpright(&turned, NULL, &turned);
    }
    BuildPlacedObjectTransform(self, transformIn, &transform);
    BuildMatrixFromRotationAndTranslation(&self->worldPos, &turned, &transform.matrix);
    if (self->keyframeCount > 0) {
        Mat4A bob;
        self->cycleTime += g_gameClock.dt;
        while (2.0f * self->halfCycle <= self->cycleTime) {
            self->cycleTime -= 2.0f * self->halfCycle;
        }
        // Forward through the keyframes in the first half of the cycle, back in the second.
        s32 index = (s32)((f32)self->keyframeCount * self->cycleTime / self->halfCycle);
        if (index >= self->keyframeCount) {
            index = 2 * self->keyframeCount - 1 - index;
        }
        TransformObject* keyframe = self->keyframes[index];
        BuildMatrixFromRotationAndTranslation(&keyframe->pos, &keyframe->rot, &bob);
        transform.matrix = MultiplyMatrices(transform.matrix, bob);
    }
    DrawPlacedObjectTree(self, camera, &transform);
}

// The button code "Collect All Clue Bottles in Current Level": finds every bottle and removes
// the breakables that hold them.
void CollectAllClueBottles(s32 arg)
{
    ClueBottle* bottles[CLUE_BOTTLE_GATHER_CAPACITY];
    s32 count = GatherObjectsOfClass(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD,
                                     CLASS_CLUE_BOTTLE, NULL, ARRAY_COUNT(bottles), bottles);
    for (s32 i = count - 1; i >= 0; i--) {
        MarkClueBottleFound(bottles[i]);
        if (bottles[i]->parent && IsObjectOfKind(bottles[i]->parent, CLASS_BREAKABLE)) {
            BaseObject* holder = bottles[i]->parent;
            holder->desc->removeFromParent(holder);
        }
    }
    g_clueBottleCaption.vt->show(&g_clueBottleCaption);
}

// The button code "Unlock All Thievius Raccoonus Pages" (value VAULT_REWARD_ALL).
void SetVaultRewards(s32 value)
{
    g_saveData->vaultRewards = value;
}

// Whether a vault with this reward must stay shut: the last of the game's vaults opens only once the
// story is finished.
s32 IsLastVaultLocked(s32 reward)
{
    if ((g_saveData->vaultRewards & VAULT_REWARD_ALL) == VAULT_REWARD_ALL) {
        return 0;
    }
    if (ComputeCompletedGoals() & LEVEL_FLAG_KEY) {
        return 0;
    }
    if (((g_saveData->vaultRewards | reward) & VAULT_REWARD_ALL) != VAULT_REWARD_ALL) {
        return 0;
    }
    return 1;
}

// Opens an episode (EPISODE_NONE: the one being played): all its levels count as visited and its key locks as
// opened.
void UnlockEpisode(s32 index)
{
    if (index == EPISODE_NONE) {
        index = g_saveData->episodeIndex;
    }
    EpisodeProgress* episode = &g_saveData->episodes[index];
    for (s32 i = 0; i < EPISODE_LEVEL_COUNT; i++) {
        episode->levels[i].flags |= LEVEL_FLAG_VISITED;
    }
    episode->flags |= EPISODE_FLAG_VISITED | EPISODE_FLAG_KEY_LOCKS;
}

// The button code "Unlock All Levels". In the hideout it reloads the level, so that the episode
// choice shows them.
void UnlockAllLevels(s32 arg)
{
    for (s32 i = 0; i < EPISODE_COUNT; i++) {
        UnlockEpisode(i);
    }
    if (g_elementStack.resumeState == ELEMENT_STACK_HIDEOUT) {
        ReloadLevel(RELOAD_LEVEL_KEEP_LIVES);
    }
}
