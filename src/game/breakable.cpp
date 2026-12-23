// SPDX-License-Identifier: CC0-1.0
// The breakables (breakable.h) with their debris (debris.h) and the land mine.
#include "common.h"
#include "collider.h"
#include "object_motion.h"
#include "class_id.h"
#include "assist_controller.h"
#include "debris.h"
#include "effect_spawner.h"
#include "breakable.h"
#include "sound_params.h"
#include "controllable.h"
#include "hit_request.h"
#include "object_message.h"
#include "object_event.h"
#include "attack_kind.h"
#include "triggered_effect.h"
#include "vu0.h"
#include "list_walk.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/effect_spawner.h"
#include "functions/triggered_effect.h"
#include "functions/object_finder.h"
#include "functions/signal_repeater.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/collectible.h"
#include "functions/pad_input.h"
#include "functions/explosive_hat.h"
#include "functions/assist_controller.h"
#include "functions/sound_system.h"
#include "functions/controllable.h"
#include "functions/breakable.h"
#include "functions/world.h"
#include "functions/placed_object.h"
#include "functions/object_class.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/math_helpers.h"
#include "pickup.h"
#include "scalar_math.h"
#include "object_finder.h"
#include "sound_effect.h"
#include "sound_effect_id.h"

#define BREAKABLE_HIT_PAD_PATTERN 9         // the pad rumble a strike by Sly starts
#define BREAKABLE_HIT_PAD_SECONDS 0.3f

// Sets a breakable up to break at the first strike; every attack but the hook's strikes it.
void InitBreakable(Breakable* self)
{
    InitCollider(self);
    self->outwardScaleMin = 0.8f;
    self->outwardScaleMax = 1.2f;
    self->hitsToBreak = 1;
    self->knockScale = 1.0f;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE_LANDING] = OBJECT_EVENT_FLAG_STRIKE;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_PROJECTILE] = OBJECT_EVENT_FLAG_STRIKE;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_JUMP_ATTACK] = OBJECT_EVENT_FLAG_STRIKE;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE] = OBJECT_EVENT_FLAG_STRIKE;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_CANE] = OBJECT_EVENT_FLAG_STRIKE;
    self->flagIndex = TakeFlagTableIndex(&g_flagTable);
    self->breakEffectId = OBJECT_ID_NONE;
}

// Loads a breakable and finds the effect it plays when it breaks: the object of breakEffectId, or
// without one the triggered effects among its children.
void LoadBreakable(Breakable* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    if (self->breakEffectId == OBJECT_ID_NONE) {
        FindOrGroupTriggeredEffects(&self->breakEffect, self);
        return;
    }
    BaseObject* effect = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_DESCENDANTS,
                                             self->breakEffectId, self);
    self->breakEffect = (TriggeredEffect*)effect;
    if (effect) {
        StartAndDetachObject(effect);
    }
}

// Copies a breakable; the copy keeps its own flag-table index and has its own break sound.
void CopyBreakable(Breakable* self, Breakable* other)
{
    s32 ownFlagIndex = self->flagIndex;
    CopyCollider(self, other);
    self->flagIndex = ownFlagIndex;
    if (other->breakSound) {
        self->breakSound = (SoundParams*)CopyToFrontMemory(sizeof(SoundParams), other->breakSound);
    }
}

// Starts a breakable. Its contents are taken once the whole level has started.
void StartBreakable(Breakable* self)
{
    StartPlacedObject(self);
    AppendQueuedCall(self->world, (QueuedCallFn)TakeBreakableContents, self, 0, 0);
}

// Records one child of a breakable in its contents and takes it out of the world, unless it is one
// that stays there.
static inline void TakeBreakableChild(Breakable* self, PlacedObject* child)
{
    s32 i;
    BreakableContent* content;
    if (self->breakPending) {
        if (!IsObjectOfKind(child, CLASS_CLUE_BOTTLE)) {
            return;
        }
        s32 found;
        GetClueBottleFound((ClueBottle*)child, &found);
        if (found) {
            return;
        }
    }
    if (IsObjectOfKind(child, CLASS_AIM_SPOT) || IsObjectOfKind(child, CLASS_EFFECT_BURST)
        || IsObjectOfKind(child, CLASS_OBJECT_GROUP)) {
        return;
    }
    if (IsObjectOfKind(child, CLASS_DEBRIS)) {
        ((Debris*)child)->holder = self;
    }
    for (i = 0; i < self->contentCount; i++) {
        content = &self->contents[i];
        if (MatchesObjectId(child, content->id)) {
            content->object = child;
            switch (content->kind) {
            case BREAKABLE_CONTENT_IGNORED:
            case BREAKABLE_CONTENT_FLUNG:
            case BREAKABLE_CONTENT_AT_REST:
                return;     // it stays in the world
            case BREAKABLE_CONTENT_HIDDEN_AT_REST:
            case BREAKABLE_CONTENT_HIDDEN_FLUNG:
            default:
                break;
            }
            break;
        }
    }
    if (i >= self->contentCount) {
        // Bug: the capacity is not checked, so with too many children this writes past the contents.
        content = &self->contents[self->contentCount++];
        content->kind = BREAKABLE_CONTENT_HIDDEN_FLUNG;
        content->object = child;
    }
    child->desc->removeFromParent(child);
}

// Queued by StartBreakable: takes what the breakable holds out of the world until it breaks. Each
// child goes to the entry that names its id, or to a new BREAKABLE_CONTENT_HIDDEN_FLUNG one; aim
// spots, effect bursts and object groups stay where they are. One already broken before a reload
// breaks again on its next update, and gives back only the clue bottles not found yet.
void TakeBreakableContents(Breakable* self)
{
    if (TestFlagTableBit(&g_flagTable, self->flagIndex)) {
        self->breakPending = 1;
    }
    ListWalk walk(&self->children);
    while (PlacedObject* child = NextInList<PlacedObject>(&walk)) {
        TakeBreakableChild(self, child);
    }
}

// Updates a breakable and breaks it open when that is pending.
void UpdateBreakable(Breakable* self, f32 dt)
{
    UpdateCollider(self, dt);
    if (self->breakPending != 0) {
        self->breakPending = 0;
        self->descriptor()->breakOpen(self);
    }
}

// Handles an attack on a breakable by an object that can break it or whose class always counts. A knock
// pushes it. A strike counts one hit, with a rumble when Sly deals it by hand, and the last one
// needed breaks it open. Returns 0 when it takes no notice of the attack.
s32 HandleBreakableObjectEvent(Breakable* self, ObjectEvent* ev)
{
    if (self->broken != 0) {
        return 1;
    }
    if (ev->eventFlags == 0 || !ev->source || (ev->source->desc->flags & CLASS_FLAG_COLLIDER) == 0) {
        return 0;
    }
    s32 i;
    for (i = 0; i < self->attackerKindCount; i++) {
        if (IsObjectOfKind(ev->source, self->attackerKinds[i])) {
            break;
        }
    }
    if (i >= self->attackerKindCount && !CanObjectBreak(self, ev->source)) {
        return 0;
    }
    if ((ev->eventFlags & OBJECT_EVENT_FLAG_ABSORB) != 0) {
        return 1;
    }
    if ((ev->eventFlags & OBJECT_EVENT_FLAG_KNOCK) != 0) {
        Vec4 push;
        Vu0::Q(push) = Vu0::MulX(Vu0::Q(ev->velocity), Vu0::LoadScalar(self->knockScale));
        SetColliderAnchors(self, ANCHOR_FREE, NULL, ANCHOR_FREE, NULL);
        KnockCollider(self, ev->strength, &ev->pos, &push);
    }
    if ((ev->eventFlags & OBJECT_EVENT_FLAG_STRIKE) == 0) {
        return 1;
    }
    if (ev->source == GetActiveControllable() && (ev->attackMask & ATTACK_KIND_PROJECTILE) == 0) {
        StartPadRecordPattern(&g_padRecord, BREAKABLE_HIT_PAD_PATTERN, BREAKABLE_HIT_PAD_SECONDS);
    }
    self->hitCount++;
    void* args[] = { &self->hitCount };
    TriggerScriptEvent(self, SCRIPT_EVENT_HIT_COUNT, 1, args);
    if (self->hitCount >= self->hitsToBreak) {
        self->descriptor()->breakOpen(self);
    }
    return 1;
}

// Whether a breakable's content is let go at rest rather than flung.
static inline bool IsReleasedAtRest(s32 kind)
{
    return kind == BREAKABLE_CONTENT_HIDDEN_AT_REST || kind == BREAKABLE_CONTENT_AT_REST;
}

// Breaks a breakable open, once: lets go of its contents by their kind, plays its effect, drops its
// coins and plays its sound, leaves the world unless it stays when broken, and tells its listeners
// and its script. One restored as broken after a reload skips the effect, the coins and the sound.
void BreakOpen(Breakable* self)
{
    if (self->broken != 0) {
        return;
    }
    s32 wasBroken = TestFlagTableBit(&g_flagTable, self->flagIndex) != 0;
    if (self->staysIntact == 0) {
        for (s32 i = 0; i < self->contentCount; i++) {
            BreakableContent* content = &self->contents[i];
            ObjectNotice msg;
            if (content->kind == BREAKABLE_CONTENT_IGNORED) {
                continue;
            }
            PlacedObject* object = content->object;
            if (!object || IsWorldBodyLimitReached(self->world, object, MatchesObjectId(object, self->alwaysReleasedId))) {
                continue;
            }
            // Fling it outward from the center, with a random push and spin.
            if ((object->desc->flags & CLASS_FLAG_PLACED_OBJECT) && !IsReleasedAtRest(content->kind)) {
                Vec4 velocity;
                Vec4 spinVelocity;
                f32 randX = RandomFloatInRange(-self->flingSpeed, self->flingSpeed);
                f32 randY = RandomFloatInRange(-self->flingSpeed, self->flingSpeed);
                f32 randZ = RandomFloatInRange(-self->flingSpeed, self->flingSpeed);
                u128 push = Vu0::FromFloats(randX, randY, randZ);
                Vu0::Set(velocity, push);
                f32 scale = RandomFloatInRange(self->outwardScaleMin, self->outwardScaleMax);
                Vu0::Set(velocity, Vu0::MulAddX(push, Vu0::Q(object->pos), Vu0::Scalar(scale)));
                object->descriptor()->setVelocity(object, &velocity);
                f32 spinX = RandomFloatInRange(-self->flingSpin, self->flingSpin);
                f32 spinY = RandomFloatInRange(-self->flingSpin, self->flingSpin);
                f32 spinZ = RandomFloatInRange(-self->flingSpin, self->flingSpin);
                Vu0::Q(spinVelocity) = Vu0::FromFloats(spinX, spinY, spinZ);
                object->descriptor()->setSpin(object, &spinVelocity);
                if (object->desc->flags & CLASS_FLAG_COLLIDER) {
                    SetColliderAnchors((Collider*)object, ANCHOR_FREE, NULL, ANCHOR_FREE, NULL);
                }
            }
            // Back into the world: a flung collider free in the level, anything else under the
            // breakable's parent.
            if (content->kind == BREAKABLE_CONTENT_HIDDEN_FLUNG || content->kind == BREAKABLE_CONTENT_HIDDEN_AT_REST) {
                object->desc->addToParent(object);
            }
            if (!IsReleasedAtRest(content->kind) && (object->desc->flags & CLASS_FLAG_COLLIDER)) {
                object->desc->reparent(object, NULL);
            } else {
                object->desc->reparent(object, self->parent);
            }
            // Stop what is let go at rest; stand a flung clue bottle or pickup upright.
            if (object->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
                if (IsReleasedAtRest(content->kind)) {
                    StopObject(object);
                } else if (IsObjectOfKind(object, CLASS_CLUE_BOTTLE) || IsObjectOfKind(object, CLASS_PICKUP)) {
                    Mat3 upright;
                    RotateMatrixUpright(&object->rot, NULL, &upright);
                    object->descriptor()->setRotation(object, &upright);
                    object->descriptor()->setSpin(object, &g_zeroVector);
                    if (IsObjectOfKind(object, CLASS_CLUE_BOTTLE)) {
                        SetColliderAnchors((Collider*)object, ANCHOR_FREE, NULL, ANCHOR_LOCKED, NULL);
                    } else if (IsObjectOfKind(object, CLASS_TREASURE_KEY)) {
                        object->descriptor()->setState(object, PICKUP_STATE_COLLECTED);
                    } else {
                        object->descriptor()->setState(object, PICKUP_STATE_FALLING);
                    }
                }
            }
            msg.source = self;
            msg.object = (Collider*)object;
            object->desc->sendNotification(object, OBJECT_NOTIFY_RELEASED, &msg);
        }
        if (!wasBroken) {
            Vec4 point;
            ObjectMessage message;
            f32 radius;
            switch (self->breakRadiusKind) {
            case BREAK_RADIUS_INNER:
                radius = Greater(self->extentRadius, self->sphereRadius);
                break;
            case BREAK_RADIUS_OUTER:
                radius = Greater(self->boundRadius, self->outerRadius);
                break;
            }
            if (self->breakEffect) {
                message.flags = SPAWN_MESSAGE_TARGET | SPAWN_MESSAGE_SCALE;
                message.owner = self;
                message.scale = self->breakEffectScale;
                message.percent = radius;
                self->breakEffect->desc->receiveMessage(self->breakEffect, &message);
            } else {
                SpawnSmokePuff(&self->worldPos, radius);
            }
            TransformPointBetweenFrames(self, NULL, &self->coinDropPoint, &point);
            DropRewardPickups(&g_assistController, &point, self->coinDropCount, self->coinDropSkipsAssist);
            SoundParams* sound = self->breakSound;
            if (sound) {
                StartSoundEffect(sound->soundId, NULL, NULL, &self->worldPos, sound->farRange,
                                 sound->nearRange, sound->baseVolume, 0.0f, 0.0f, NULL, NULL);
            } else {
                StartSoundEffect(SOUND_EFFECT_BREAK, NULL, NULL, &self->worldPos, SOUND_DEFAULT_FAR_RANGE,
                                 SOUND_DEFAULT_NEAR_RANGE, 1.0f, 0.0f, 0.0f, NULL, NULL);
            }
        }
        if (self->staysWhenBroken == 0) {
            self->desc->removeFromParent(self);
        }
    }
    self->broken = 1;
    SetFlagTableBit(&g_flagTable, self->flagIndex);
    self->desc->sendNotification(self, OBJECT_NOTIFY_BROKEN, self);
    if (wasBroken) {
        TriggerScriptEvent(self, SCRIPT_EVENT_RESTORED, 0, NULL);
    } else {
        TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
    }
}

// Marks a breakable broken or whole again, without breaking it open.
void SetBreakableBroken(Breakable* self, s32 broken)
{
    self->broken = broken;
    if (broken != 0) {
        SetFlagTableBit(&g_flagTable, self->flagIndex);
    } else {
        ClearFlagTableBit(&g_flagTable, self->flagIndex);
    }
}

// Adds an entry for the children with an id to a breakable's contents, while there is room.
#define ADD_BREAKABLE_CONTENT(self, contentId, contentKind)                \
    if ((u32)(self)->contentCount < BREAKABLE_CONTENT_CAPACITY) {          \
        (self)->contents[(self)->contentCount].id = (contentId);           \
        (self)->contents[(self)->contentCount].kind = (contentKind);       \
        (self)->contentCount++;                                            \
    }

// The property setters that say what becomes of the children with an id.
void AddIgnoredBreakableContent(Breakable* self, s32 id)
{
    ADD_BREAKABLE_CONTENT(self, id, BREAKABLE_CONTENT_IGNORED);
}

void AddFlungBreakableContent(Breakable* self, s32 id)
{
    ADD_BREAKABLE_CONTENT(self, id, BREAKABLE_CONTENT_FLUNG);
}

void AddHiddenAtRestBreakableContent(Breakable* self, s32 id)
{
    ADD_BREAKABLE_CONTENT(self, id, BREAKABLE_CONTENT_HIDDEN_AT_REST);
}

void AddAtRestBreakableContent(Breakable* self, s32 id)
{
    ADD_BREAKABLE_CONTENT(self, id, BREAKABLE_CONTENT_AT_REST);
}

// Turns a BreakerFlag on or off. No flag left would let anything break it, so BREAKER_NOTHING
// takes their place.
static inline void SetBreakerFlag(Breakable* self, s32 flag, s32 enabled)
{
    if (enabled) {
        self->breakers = (self->breakers | flag) & ~BREAKER_NOTHING;
    } else {
        self->breakers &= ~flag;
        if (self->breakers == 0) {
            self->breakers = BREAKER_NOTHING;
        }
    }
}

void SetBreakableByPlayer(Breakable* self, s32 enabled)
{
    SetBreakerFlag(self, BREAKER_PLAYER, enabled);
}

void GetBreakableByPlayer(Breakable* self, s32* enabled)
{
    *enabled = self->breakers & BREAKER_PLAYER;
}

void SetBreakableByExplosives(Breakable* self, s32 enabled)
{
    SetBreakerFlag(self, BREAKER_EXPLOSIVE, enabled);
}

void GetBreakableByExplosives(Breakable* self, s32* enabled)
{
    *enabled = (self->breakers & BREAKER_EXPLOSIVE) != 0;
}

// Lets the object with an id break it.
void AddBreakerId(Breakable* self, s32 id)
{
    if ((u32)self->breakerIdCount < BREAKABLE_BREAKER_CAPACITY) {
        self->breakerIds[self->breakerIdCount++] = id;
        self->breakers |= BREAKER_LISTED;
    }
}

// Lets the objects of a class break it.
void AddBreakerKind(Breakable* self, s32 kind)
{
    if ((u32)self->breakerKindCount < BREAKABLE_BREAKER_CAPACITY) {
        self->breakerKinds[self->breakerKindCount++] = kind;
        self->breakers |= BREAKER_LISTED;
    }
}

// Makes the attacks of the objects of a class always count.
void AddBreakableAttackerKind(Breakable* self, s32 kind)
{
    if ((u32)self->attackerKindCount < BREAKABLE_ATTACKER_KIND_CAPACITY) {
        self->attackerKinds[self->attackerKindCount++] = kind;
        self->breakers |= BREAKER_LISTED;
    }
}

// Returns the breakable's own break sound, made on first use.
SoundParams* GetBreakSoundParams(Breakable* self)
{
    if (!self->breakSound) {
        InitSoundParams(&self->breakSound);
    }
    return self->breakSound;
}

// Whether an object can break a breakable (its breakers and the lists they name).
s32 CanObjectBreak(Breakable* self, BaseObject* object)
{
    if (self->breakers == 0) {
        return 1;
    }
    if (self->breakers & BREAKER_PLAYER && object == GetActiveControllable()) {
        return 1;
    }
    if (self->breakers & BREAKER_EXPLOSIVE && object->desc->flags & CLASS_FLAG_EXPLOSIVE) {
        return 1;
    }
    if ((self->breakers & BREAKER_LISTED) == 0) {
        return 0;
    }
    for (s32 i = 0; i < self->breakerIdCount; i++) {
        if (MatchesObjectId(object, self->breakerIds[i]) != 0) {
            return 1;
        }
    }
    for (s32 i = 0; i < self->breakerKindCount; i++) {
        if (IsObjectOfKind(object, self->breakerKinds[i])) {
            return 1;
        }
    }
    return 0;
}

// Updates a piece of debris: a flying one fades once it has been at rest for two frames or has flown
// long enough.
void UpdateDebris(Debris* self, f32 dt)
{
    UpdateCollider(self, dt);
    s32 next = self->state;
    switch (next) {
    case DEBRIS_STATE_HELD:
        break;
    case DEBRIS_STATE_FLYING:
        if (self->restFrames >= REST_FRAMES_SETTLED || self->maxFlightTime < g_gameClock.time - self->stateStartTime) {
            next = DEBRIS_STATE_FADING;
        }
        break;
    }
    SetDebrisState(self, next);
}

// A piece starts flying when the breakable that held it lets it go.
void HandleDebrisNotification(Debris* self, s32 kind, ObjectNotice* notice)
{
    HandlePlacedObjectNotification(self, kind, notice);
    if (kind == OBJECT_NOTIFY_RELEASED && (Debris*)notice->object == self) {
        SetDebrisState(self, DEBRIS_STATE_FLYING);
    }
}

// Whether a piece of debris passes through another collider: through everything but bodies of
// COLLIDER_FLAG_TREE_LOCKED and, unless it or its breakable says otherwise, other debris.
s32 TestDebrisIgnoresContact(Debris* self, Collider* other)
{
    if (other->colliderFlags & COLLIDER_FLAG_TREE_LOCKED) {
        return 0;
    }
    if (self->ignoresDebris != 0) {
        return 1;
    }
    Breakable* holder = self->holder;
    if ((!holder || holder->debrisIgnoresDebris == 0) && IsObjectOfKind(other, CLASS_DEBRIS)) {
        return 0;
    }
    return 1;
}

// Changes the state of a piece of debris; fading takes fadeTime seconds.
void SetDebrisState(Debris* self, s32 state)
{
    if (state != self->state) {
        self->state = state;
        self->stateStartTime = g_gameClock.time;
        if (state == DEBRIS_STATE_FADING) {
            FadeOutPlacedObject(self, self->fadeTime);
        }
    }
}

// Sets a strike breakable up: the player and explosives break it, and it drops the coins the assist
// controller chooses.
void InitStrikeBreakable(StrikeBreakable* self)
{
    InitBreakable(self);
    self->breakers = BREAKER_PLAYER | BREAKER_EXPLOSIVE;
    self->coinDropCount = COIN_DROP_ASSISTED;
}

// Sets a contact breakable up: only the player breaks it, and touching it changes neither its mass nor its
// anchors.
void InitContactBreakable(ContactBreakable* self)
{
    InitBreakable(self);
    self->breakers = BREAKER_PLAYER;
    self->touchedMassScale = 1.0f;
    self->linearAnchorPreset = -1;
    self->angularAnchorPreset = -1;
}

// The contact handler (end is its own end of the contact): a body that can break it changes its anchors
// and mass, and it breaks on the next update.
void HandleContactBreakableContact(ContactBreakable* self, BodyContact* contact, s32 end)
{
    if (self->broken != 0) {
        return;
    }
    Collider* other = contact->end[1 - end].body;
    if (self->breakPending != 0) {
        return;
    }
    if (!CanObjectBreak(self, other)) {
        return;
    }
    if (self->linearAnchorPreset != -1) {
        SetColliderLinearAnchorPreset(self, self->linearAnchorPreset);
    }
    if (self->angularAnchorPreset != -1) {
        SetColliderAngularAnchorPreset(self, self->angularAnchorPreset);
    }
    self->breakPending = 1;
    self->toucher = other;
    self->mass *= self->touchedMassScale;
}

// The land mine's contact handler: the contact breakable's, which also marks the controllable
// that touched it as its victim.
void HandleLandMineContact(LandMine* self, BodyContact* contact, s32 end)
{
    HandleContactBreakableContact(self, contact, end);
    if (self->broken != 0) {
        return;
    }
    BaseObject* other = contact->end[1 - end].body;
    if (IsObjectOfKind(other, CLASS_CONTROLLABLE) && CanObjectBreak(self, other)) {
        self->victim = (Controllable*)other;
    }
}

// Updates a land mine, and hits its victim if that is still what the player controls.
void UpdateLandMine(LandMine* self, f32 dt)
{
    UpdateBreakable(self, dt);
    if (self->victim) {
        if (self->victim != GetActiveControllable()) {
            self->victim = NULL;
            return;
        }
        HitRequest request;
        InitHitRequest(&request, self->hitKind, self);
        self->victim->descriptor()->applyHit(self->victim, &request);
        self->victim = NULL;
    }
}
