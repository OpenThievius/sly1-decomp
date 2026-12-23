// SPDX-License-Identifier: CC0-1.0
// The breakables (breakable.h) with their debris and the land mine, the queries of a face tree (a mesh's
// BSP tree, FaceTreeNode), and the triggers with the two colliders built on them, the switch (switch.h)
// and the trigger volume (trigger_volume.h).
#include "common.h"
#include "class_id.h"
#include "game_clock.h"
#include "list_iter.h"
#include "assist_controller.h"
#include "debris.h"
#include "effect_spawner.h"
#include "switch.h"
#include "trigger_volume.h"
#include "breakable.h"
#include "sound_params.h"
#include "controllable.h"
#include "object_message.h"
#include "object_event.h"
#include "attack_kind.h"
#include "transform_object.h"
#include "vu0.h"
#include "list_walk.h"
#include "animation.h"
#include "mesh_collision.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/effect_spawner.h"
#include "functions/signal_repeater.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/collectible.h"
#include "functions/oscillator.h"
#include "functions/pad_input.h"
#include "functions/explosive_hat.h"
#include "functions/climbable.h"
#include "functions/step_sequence.h"
#include "functions/assist_controller.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/controllable.h"
#include "functions/switch.h"
#include "functions/object_properties.h"
#include "functions/world.h"
#include "functions/placed_object.h"
#include "functions/arccosine.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/math_helpers.h"
#include "functions/memory_move.h"
#include "functions/memory_set.h"
#include "functions/object_list.h"
#include "functions/player.h"
#include "player_state.h"
#include "pickup.h"
#include "math_constants.h"
#include "scalar_math.h"
#include "object_finder.h"
#include "level_data_ids.h"
#include "state_walker.h"

#define BREAKABLE_HIT_PAD_PATTERN 9         // the pad rumble a strike by Sly starts
#define BREAKABLE_HIT_PAD_SECONDS 0.3f
#define DEFAULT_BREAK_SOUND 0x2A
#define TRIGGER_ON_SOUND 2
#define SOUND_DEFAULT_FAR_RANGE 3000.0f
#define SOUND_DEFAULT_NEAR_RANGE 300.0f

#define SWITCH_POINT_NEAR 2.0f              // how near a point counts as reached
#define SWITCH_ANGLE_NEAR 0.1f              // how near a rotation counts as reached (radians)
#define SWITCH_WALL_SLACK 1e-4f             // how far past a limit before a wall contact is made
#define SWITCH_AXIS_PICK 0.9f               // a hinge axis this close to X or Y is taken as that axis
#define SWITCH_TIP_LENGTH 100.0f            // how far out the limit test points are

// The stand-in nodes ClassifySphereInFaceTree puts on an empty side of a cut: their faces have no normal, so
// that every point lies far in front of the one and far behind the other.
MeshFace g_faceTreeBelowBounds = { { 0.0f, 0.0f, 0.0f, 0.0f }, -100000000.0f };
MeshFace g_faceTreeAboveBounds = { { 0.0f, 0.0f, 0.0f, 0.0f }, 100000000.0f };
FaceTreeNode g_faceTreeEmptyBelow = { &g_faceTreeBelowBounds, NULL, NULL };
FaceTreeNode g_faceTreeEmptyAbove = { &g_faceTreeAboveBounds, NULL, NULL };

// The state of the disc's sector check (disc_access.cpp).
s32 g_discSectorCheckState = 0;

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
// without one the effect spawners among its children.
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
static inline void TakeBreakableChild(Breakable* self, Breakable* child)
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
        content = &self->contents[self->contentCount];
        self->contentCount++;
        content->kind = BREAKABLE_CONTENT_HIDDEN_FLUNG;
        content->object = child;
    }
    child->desc->removeFromParent(child);
}

// Queued by StartBreakable: takes what the breakable holds out of the world until it breaks. Each
// child goes to the entry that names its id, or to a new BREAKABLE_CONTENT_HIDDEN_FLUNG one; aim
// spots, effect spawners and object groups stay where they are. One already broken before a reload
// breaks again on its next update, and gives back only the clue bottles not found yet.
void TakeBreakableContents(Breakable* self)
{
    ListFrame frame;
    if (TestFlagTableBit(&g_flagTable, self->flagIndex)) {
        self->breakPending = 1;
    }
    BeginListWalk(&frame, &self->children);
    for (Breakable* child = NextInList<Breakable>(&frame); child; child = NextInList<Breakable>(&frame)) {
        TakeBreakableChild(self, child);
    }
    EndListWalk(&frame);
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
    Vec4 push;
    Vec4 impulseScale;
    s32 i;

    if (self->broken != 0) {
        return 1;
    }
    if (ev->eventFlags == 0) {
        return 0;
    }
    if (!ev->source) {
        return 0;
    }
    if ((ev->source->desc->flags & CLASS_FLAG_COLLIDER) == 0) {
        return 0;
    }
    for (i = 0; i < self->attackerKindCount; i++) {
        if (IsObjectOfKind(ev->source, self->attackerKinds[i])) {
            break;
        }
    }
    if (i >= self->attackerKindCount && !CanObjectBreak(self, (Vehicle*)ev->source)) {
        return 0;
    }
    if ((ev->eventFlags & OBJECT_EVENT_FLAG_ABSORB) != 0) {
        return 1;
    }
    if ((ev->eventFlags & OBJECT_EVENT_FLAG_KNOCK) != 0) {
        Vu0::Q(impulseScale) = Vu0::LoadX(self->knockScale);
        Vu0::Q(push) = Vu0::MulX(Vu0::Q(ev->velocity), Vu0::Q(impulseScale));
        SetColliderAnchors(self, ANCHOR_FREE, NULL, ANCHOR_FREE, NULL);
        KnockCollider(self, ev->strength, &ev->pos, &push);
    }
    if ((ev->eventFlags & OBJECT_EVENT_FLAG_STRIKE) == 0) {
        return 1;
    }
    if (ev->source == GetActiveControllable() && (ev->attackMask & ATTACK_KIND_PROJECTILE) == 0) {
        StartPadRecordPattern(&g_padRecord, BREAKABLE_HIT_PAD_PATTERN, BREAKABLE_HIT_PAD_SECONDS);
    }
    s32* hitCount = &self->hitCount;
    self->hitCount++;
    TriggerScriptEvent(self, SCRIPT_EVENT_HIT_COUNT, 1, &hitCount);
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
            Breakable* object = content->object;
            if (!object) {
                continue;
            }
            if (IsWorldBodyLimitReached(self->world, object, MatchesObjectId(object, self->alwaysReleasedId))) {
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
                randX = RandomFloatInRange(-self->flingSpin, self->flingSpin);
                randY = RandomFloatInRange(-self->flingSpin, self->flingSpin);
                randZ = RandomFloatInRange(-self->flingSpin, self->flingSpin);
                Vu0::Q(spinVelocity) = Vu0::FromFloats(randX, randY, randZ);
                object->descriptor()->setSpin(object, &spinVelocity);
                if (object->desc->flags & CLASS_FLAG_COLLIDER) {
                    SetColliderAnchors(object, ANCHOR_FREE, NULL, ANCHOR_FREE, NULL);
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
                    object->descriptor()->setVelocity(object, &g_zeroVector);
                    object->descriptor()->setSpin(object, &g_zeroVector);
                } else if (IsObjectOfKind(object, CLASS_CLUE_BOTTLE) || IsObjectOfKind(object, CLASS_PICKUP)) {
                    Mat3 upright;
                    RotateMatrixUpright(&object->rot, NULL, &upright);
                    object->descriptor()->setRotation(object, &upright);
                    object->descriptor()->setSpin(object, &g_zeroVector);
                    if (IsObjectOfKind(object, CLASS_CLUE_BOTTLE)) {
                        SetColliderAnchors(object, ANCHOR_FREE, NULL, ANCHOR_LOCKED, NULL);
                    } else if (IsObjectOfKind(object, CLASS_TREASURE_KEY)) {
                        object->PlacedObject::descriptor()->setState(object, PICKUP_STATE_COLLECTED);
                    } else {
                        object->PlacedObject::descriptor()->setState(object, PICKUP_STATE_FALLING);
                    }
                }
            }
            msg.source = self;
            msg.object = object;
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
            BaseObject* effect = self->breakEffect;
            if (effect) {
                message.flags = SPAWN_MESSAGE_TARGET | SPAWN_MESSAGE_SCALE;
                message.owner = self;
                message.scale = self->breakEffectScale;
                message.percent = radius;
                effect->desc->receiveMessage(effect, &message);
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
                StartSoundEffect(DEFAULT_BREAK_SOUND, NULL, NULL, &self->worldPos, SOUND_DEFAULT_FAR_RANGE,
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
void* GetBreakSoundParams(Breakable* self)
{
    if (!self->breakSound) InitSoundParams(&self->breakSound);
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
    if (next != DEBRIS_STATE_HELD) {
        if (next == DEBRIS_STATE_FLYING
            && (self->restFrames >= REST_FRAMES_SETTLED || self->maxFlightTime < g_gameTime - self->stateStartTime)) {
            next = DEBRIS_STATE_FADING;
        }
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
    if (!holder || holder->debrisIgnoresDebris == 0) {
        if (IsObjectOfKind(other, CLASS_DEBRIS)) {
            return 0;
        }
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

// Sets a strike breakable up: Sly and explosives break it, and it drops the coins the assist
// controller chooses.
void InitStrikeBreakable(StrikeBreakable* self)
{
    InitBreakable(self);
    self->breakers = BREAKER_PLAYER | BREAKER_EXPLOSIVE;
    self->coinDropCount = COIN_DROP_ASSISTED;
}

// Sets a contact breakable up: only Sly breaks it, and touching it changes neither its mass nor its
// anchors.
void InitContactBreakable(ContactBreakable* self)
{
    InitBreakable(self);
    self->breakers = BREAKER_PLAYER;
    self->touchedMassScale = 1.0f;
    self->linearAnchorPreset = -1;
    self->angularAnchorPreset = -1;
}

// The contact handler (end is its own end of the contact): a body that can break it breaks it on the
// next update, after its anchors and mass change for the fall.
void HandleContactBreakableContact(ContactBreakable* self, BodyContact* contact, s32 end)
{
    if (self->broken != 0) return;
    Collider* other = contact->end[1 - end].body;
    if (self->breakPending != 0) return;
    if (!CanObjectBreak(self, other)) return;
    if (self->linearAnchorPreset != -1) SetColliderLinearAnchorPreset(self, self->linearAnchorPreset);
    if (self->angularAnchorPreset != -1) SetColliderAngularAnchorPreset(self, self->angularAnchorPreset);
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
    HitRequest request;
    UpdateBreakable(self, dt);
    if (self->victim) {
        if (self->victim != GetActiveControllable()) {
            self->victim = NULL;
            return;
        }
        InitHitRequest(&request, self->hitKind, self);
        Controllable* victim = self->victim;
        victim->descriptor()->applyHit(victim, &request);
        self->victim = NULL;
    }
}

// An entry of the tree walk's stack: the part of the segment from start on, in a subtree.
struct TreeWalkEntry {
    FaceTreeNode* node;     // the subtree still to walk (null: the segment is in a leaf)
    f32 start;              // where the part starts
    FaceTreeNode* solid;    // the node behind whose face the part lies (null: in front)
    MeshFace* face;         // the face crossed at start
};

// Returns the point a fraction t along the segment from segStart to segEnd.
static inline u128 PointAlongSegment(Vec4* segStart, Vec4* segEnd, f32 t)
{
    return Vu0::MulXSum(Vu0::Vec::Of(*segStart), Vu0::Vec::Scalar(1.0f - t), Vu0::Vec::Of(*segEnd), Vu0::Vec::Scalar(t)).q;
}

// Intersects a segment with a face tree: writes to spans (at most max) each run of the segment
// that lies inside the solid, with the points, the fractions of the segment and the faces where it
// enters and leaves. With groups (one per node) a run is also split where the solid node's group
// changes. Returns the number of runs.
s32 CollectFaceTreeSpans(FaceTreeNode* root, Vec4* segStart, Vec4* segEnd, s32* groups, s32 max, ColliderSpan* spans)
{
    TreeWalkEntry cur;
    TreeWalkEntry stack[32];
    TreeWalkEntry* top = stack;
    ColliderSpan* span = NULL;
    ColliderSpan* freeSpan = spans;
    // The whole segment from the root, and below it on the stack its end (0 to 1, in front).
    cur.node = root;
    cur.start = 0.0f;
    cur.solid = NULL;
    cur.face = NULL;
    top->node = NULL;
    top->start = 1.0f;
    top->solid = NULL;
    top->face = NULL;
    for (;;) {
        // A leaf: a solid part either extends the open span (same exit face, same group) or
        // starts a new one; then take the next part from the stack.
        while (!cur.node) {
            if (cur.solid) {
                if (span && cur.face == span->exitFace &&
                    (!groups || span->group == groups[cur.solid - root])) {
                    Vu0::Q(span->point[1]) = PointAlongSegment(segStart, segEnd, top->start);
                    span->exitFace = top->face;
                    const Vec4* exitNormal = &top->face->normal;
                    if (!exitNormal) {
                        exitNormal = &g_zeroVector;
                    }
                    span->normal[1] = *exitNormal;
                    span->time[1] = top->start;
                } else {
                    if (freeSpan - spans >= max) {
                        return max;
                    }
                    span = freeSpan++;
                    FillMemory(span, 0, sizeof(ColliderSpan));
                    Vu0::Q(span->point[0]) = PointAlongSegment(segStart, segEnd, cur.start);
                    Vu0::Q(span->point[1]) = PointAlongSegment(segStart, segEnd, top->start);
                    span->entryFace = cur.face;
                    span->exitFace = top->face;
                    if (cur.face) {
                        span->normal[0] = cur.face->normal;
                    }
                    if (top->face) {
                        span->normal[1] = top->face->normal;
                    }
                    span->time[0] = cur.start;
                    span->time[1] = top->start;
                    if (groups) {
                        span->group = groups[cur.solid - root];
                    }
                }
            }
            if (top <= stack) {
                return freeSpan - spans;
            }
            cur = *top;
            top--;
        }
        // A node: both ends on one side follow that side; a crossing within the part splits it,
        // the far piece pushed for later.
        FaceTreeNode* node = cur.node;
        MeshFace* face = node->face;
        f32 startDistance = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Vec::Of(*segStart), Vu0::Vec::Of(face->normal))) - face->dist;
        f32 endDistance = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(*segEnd), Vu0::Vec::Of(face->normal))) - face->dist;
        if (startDistance <= 0.0f && endDistance <= 0.0f) {
            cur.solid = node;
            cur.node = node->back;
            continue;
        }
        if (startDistance > 0.0f && endDistance > 0.0f) {
            cur.solid = NULL;
            cur.node = cur.node->front;
            continue;
        }
        // Where the segment crosses the plane, and the distances at the part's two ends.
        f32 crossAt = startDistance / (startDistance - endDistance);
        f32 partStartDistance = endDistance * cur.start + (1.0f - cur.start) * startDistance;
        f32 partEndDistance = endDistance * top->start + (1.0f - top->start) * startDistance;
        if (cur.start < crossAt && crossAt < top->start) {
            top++;
            top->start = crossAt;
            top->face = cur.node->face;
            if (partStartDistance <= 0.0f) {
                top->solid = NULL;
                top->node = cur.node->front;
            } else {
                top->solid = cur.node;
                top->node = cur.node->back;
            }
        }
        if (partStartDistance < 0.0f || (partStartDistance == 0.0f && partEndDistance <= 0.0f)) {
            cur.solid = cur.node;
            cur.node = cur.node->back;
        } else {
            cur.solid = NULL;
            cur.node = cur.node->front;
        }
    }
}

// Returns the side of a face tree a sphere is on (FaceTreeSide). A node the sphere cuts, with sides that
// answer differently, is copied to *output with its children replaced by the cut parts of the two sides,
// so that the nodes written form the part of the tree the sphere touches and the last one is its root.
s32 ClassifySphereInFaceTree(FaceTreeNode* node, Vec4* center, f32 radius, FaceTreeNode** output)
{
    f32 distance;
    s32 answer;
    while (node) {
        MeshFace* face = node->face;
        f32 dot = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(*center), Vu0::Q(face->normal)));
        distance = dot - face->dist;
        if (radius < distance) {
            node = node->front;
            continue;
        }
        if (distance < -radius) {
            node = node->back;
            continue;
        }
        s32 belowAnswer;
        s32 aboveAnswer;
        FaceTreeNode* belowCut;
        FaceTreeNode* aboveCut;
        if (node->back) {
            belowAnswer = ClassifySphereInFaceTree(node->back, center, radius, output);
            belowCut = *output - 1;
        } else {
            belowAnswer = FACE_TREE_INSIDE;
        }
        if (node->front) {
            aboveAnswer = ClassifySphereInFaceTree(node->front, center, radius, output);
            aboveCut = *output - 1;
        } else {
            aboveAnswer = FACE_TREE_OUTSIDE;
        }
        if (belowAnswer == aboveAnswer && aboveAnswer != FACE_TREE_CUT) {
            answer = aboveAnswer;
        } else {
            (*output)->face = node->face;
            switch (belowAnswer) {
            case FACE_TREE_INSIDE:
                (*output)->back = NULL;
                break;
            case FACE_TREE_OUTSIDE:
                (*output)->back = &g_faceTreeEmptyBelow;
                break;
            case FACE_TREE_CUT:
                (*output)->back = belowCut;
                break;
            }
            switch (aboveAnswer) {
            case FACE_TREE_INSIDE:
                (*output)->front = &g_faceTreeEmptyAbove;
                break;
            case FACE_TREE_OUTSIDE:
                (*output)->front = NULL;
                break;
            case FACE_TREE_CUT:
                (*output)->front = aboveCut;
                break;
            }
            answer = FACE_TREE_CUT;
            (*output)++;
        }
        goto done;
    }
    // A leaf: the side of the last plane it is on.
    answer = radius < distance;
done:
    return answer;
}

// Returns the node behind whose face the part of the solid that holds a point lies, or null when the point is
// outside the solid.
FaceTreeNode* FindFaceTreeNodeForPoint(Vec4* pos, FaceTreeNode* node)
{
    u128 p = Vu0::Q(*pos);
    for (;;) {
        if (Vu0::ToFpuFloat(Vu0::Dot(p, Vu0::Q(node->face->normal))) - node->face->dist < 0.0001f) {
            if (!node->back) {
                return node;
            }
            node = node->back;
        } else {
            node = node->front;
            if (!node) {
                return NULL;
            }
        }
    }
}

// Returns a pointer into one block moved to the same place in a copy of the block.
template <class T> static inline T* RelocatePointer(T* pointer, void* oldBase, void* newBase)
{
    return (T*)((u8*)newBase + ((u8*)pointer - (u8*)oldBase));
}

// Copies the face tree of mesh for copy, a copy of the mesh: the new nodes, in front memory, point at
// the copy's faces.
void CloneFaceTree(CollisionMesh* mesh, MeshTree* src, CollisionMesh* copy, MeshTree* dst)
{
    dst->count = src->count;
    dst->cutNodeCapacity = src->cutNodeCapacity;
    dst->nodes = (FaceTreeNode*)AllocateFrontMemory(src->count * sizeof(FaceTreeNode));
    for (s32 i = 0; i < dst->count; i++) {
        FaceTreeNode* srcNode = &src->nodes[i];
        FaceTreeNode* dstNode = &dst->nodes[i];
        dstNode->face = RelocatePointer(srcNode->face, mesh->faces, copy->faces);
        dstNode->back = srcNode->back ? RelocatePointer(srcNode->back, src->nodes, dst->nodes) : NULL;
        dstNode->front = srcNode->front ? RelocatePointer(srcNode->front, src->nodes, dst->nodes) : NULL;
    }
}

// The pass of the world's queued calls a trigger turned on before a reload is restored in, after the
// level has settled.
#define TRIGGER_RESTORE_PASS 0xC

// Finds the clips one side of a trigger lists, looking from context, and starts each.
void FindTriggerClips(World* world, TriggerClips* side, BaseObject* context)
{
    s32 count = side->ids.count;
    s32* ids = side->ids.values;
    for (s32 i = 0; i < count; i++) {
        BaseObject* clip = FindFirstObjectById(world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, ids[i], context);
        if (clip) {
            AddTriggerClip(side, clip);
            StartAndDetachObject(clip);
        }
    }
}

// Whether an object has one of the ids of a list.
s32 IsObjectInIdList(TriggerIdList* list, BaseObject* object)
{
    s32 i = list->count - 1;
    s32* ids = list->values;
    for (; i >= 0; i--) {
        if (MatchesObjectId(object, ids[i]) != 0) {
            return 1;
        }
    }
    return 0;
}

// Adds a clip to one side of a trigger. Returns false once the side is full.
// Bug: the callers ignore the result, so further clips are written past the list.
bool AddTriggerClip(TriggerClips* side, BaseObject* clip)
{
    side->clips.values[side->clips.count++] = clip;
    return side->clips.count < TRIGGER_CLIP_CAPACITY;
}

// Adds a clip's id to a list. Returns false once the list is full.
// Bug: the callers ignore the result, so further ids are written past the list.
bool AddTriggerClipId(TriggerIdList* list, s32 id)
{
    list->values[list->count++] = id;
    return list->count < TRIGGER_CLIP_CAPACITY;
}

void InitTrigger(Trigger* self)
{
    self->flagIndex = TakeFlagTableIndex(&g_flagTable);
    self->sequenceId = OBJECT_ID_NONE;
}

// Loads the trigger of a collider: the clips among the collider's children that neither side lists
// play on turning on.
void LoadTrigger(Trigger* self, Collider* collider)
{
    ListFrame it;
    BeginListWalk(&it, &collider->children);
    self->owner = collider;
    BaseObject* child;
    while ((child = NextInList<BaseObject>(&it))) {
        if (child->desc->flags & CLASS_FLAG_ANIMATION && !IsObjectInIdList(&self->sides[TRIGGER_SIDE_OFF].ids, child)
            && !IsObjectInIdList(&self->sides[TRIGGER_SIDE_ON].ids, child)) {
            AddTriggerClip(&self->sides[TRIGGER_SIDE_ON], child);
        }
    }
    EndListWalk(&it);
}

// Starts a trigger: finds the clips of both sides, and turns a persistent one that was on before a
// reload on again.
void StartTrigger(Trigger* self)
{
    self->mode = TRIGGER_MODE_UNSET;
    World* world = self->owner->world;
    for (s32 side = 0; side < TRIGGER_SIDE_COUNT; side++) {
        FindTriggerClips(world, &self->sides[side], self->owner);
    }
    if (self->persistent != 0 && TestFlagTableBit(&g_flagTable, self->flagIndex)) {
        AppendQueuedCall(world, (QueuedCallFn)RestoreTrigger, self, 0, 0);
    }
}

// Queued by StartTrigger: waits for TRIGGER_RESTORE_PASS, then turns the trigger on as restored.
void RestoreTrigger(Trigger* self, s32 pass)
{
    if (pass == 0) {
        AppendQueuedCall(self->owner->world, (QueuedCallFn)RestoreTrigger, self, TRIGGER_RESTORE_PASS, 0);
    } else {
        TurnTriggerOn(self, 1, 1);
    }
}

// Sets the on state (isOn) or off state of a walker the trigger drives (SetWalkerTarget).
void SetTriggerWalkerTarget(Trigger* self, s32 isOn, s32 id, s32 graphId, s32 state)
{
    SetWalkerTarget(self->walkerTargets, TRIGGER_WALKER_TARGET_CAPACITY, &self->walkerTargetCount, isOn, id, graphId, state);
}

// Changes a trigger's mode: going from off to on turns it on, and going from any mode to off turns
// it off.
void SetTriggerMode(Trigger* self, s32 mode)
{
    s32 old = self->mode;
    if (mode == old) {
        return;
    }
    s32 turnsOn = old == TRIGGER_MODE_OFF && mode == TRIGGER_MODE_ON;
    s32 turnsOff = old != TRIGGER_MODE_UNSET && mode == TRIGGER_MODE_OFF;
    self->mode = mode;
    self->modeStartTime = g_gameClock.time;
    ResetRootRestFrames(self->owner);
    if (turnsOn != 0) {
        TurnTriggerOn(self, 0, 0);
    }
    if (turnsOff != 0) {
        TurnTriggerOff(self, 0);
    }
}

// Sets the on state (isOn) or off state of the walker with a graph id on the object with an id, in a
// table of walker targets, adding an entry for it if need be. Returns 0 when the table is full.
s32 SetWalkerTarget(WalkerTarget* table, s32 capacity, s32* count, s32 isOn, s32 id, s32 graphId, s32 state)
{
    for (s32 i = 0; i < *count; i++) {
        WalkerTarget* existing = &table[i];
        if (existing->id == id && (existing->graphId == OBJECT_ID_NONE || existing->graphId == graphId)) {
            if (isOn != 0) {
                existing->onState = state;
            } else {
                existing->offState = state;
            }
            return 1;
        }
    }
    s32 used = *count;
    // Bug: the last entry of the table is never used.
    if (used + 1 >= capacity) {
        return 0;
    }
    *count = used + 1;
    table[used].id = id;
    table[used].graphId = graphId;
    if (isOn != 0) {
        table[used].onState = state;
        table[used].offState = STATE_WALKER_KEY_NONE;
    } else {
        table[used].offState = state;
        table[used].onState = STATE_WALKER_KEY_NONE;
    }
    return 1;
}

// Sends the walkers of a table to their on states or off states.
void SendWalkersToTargets(World* self, s32 count, WalkerTarget* targets, void* context, s32 isOn)
{
    PlacedObject* found;
    for (s32 i = 0; i < count; i++) {
        WalkerTarget* target = &targets[i];
        if (GatherObjectsWithId(self,
                                OBJECT_SEARCH_TRUE_COUNT | OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                target->id, context, 1, &found) != 1) {
            // Bug: an entry whose object is not found, or has another of the same id just as near in the tree,
            // leaves out the entries after it too.
            return;
        }
        StateWalker* walker = FindObjectStateWalker(found, target->graphId);
        if (walker) {
            s32 state = isOn != 0 ? target->onState : target->offState;
            if (state != STATE_WALKER_KEY_NONE) {
                SetStateWalkerTarget(walker, state);
            }
        }
    }
}

// Does what one side of a trigger lists: plays its clips, each on the object it names, sends the
// walkers to their states and starts (on) or resets (off) the step sequence. A clip plays on from
// where it is, or, for a reversed trigger, from the end it plays away from; with seekToEnd one that
// holds at its end jumps there at once. A restored trigger leaves the step sequence alone.
void RunTriggerSide(Trigger* self, s32 side, s32 seekToEnd, s32 restored)
{
    s32 count = self->sides[side].clips.count;
    BaseObject** clips = self->sides[side].clips.values;
    for (s32 i = 0; i < count; i++) {
        Animation* clip = (Animation*)clips[i];
        BaseObject* target;
        s32 seek;
        if (MatchesObjectId(self->owner, clip->subjectId)) {
            target = self->owner;
        } else if (clip->subjectId != OBJECT_ID_NONE) {
            target = FindNearestObjectById(self->owner->world, clip->subjectId, self->owner);
        } else {
            target = NULL;
        }
        if (seekToEnd != 0 && clip->endMode == ANIM_END_HOLD) {
            seek = self->clipSpeed >= 0.0f ? ANIM_SEEK_FROM_END : ANIM_SEEK_ABSOLUTE;
            FindOrCreateSeekedAnimationPlayer(clip, target, seek, 0, 0.0f, self->clipSpeed);
        } else if (self->reversed != 0) {
            f32 speed = self->clipSpeed;
            seek = ANIM_SEEK_ABSOLUTE;
            if (speed < 0.0f) {
                seek = ANIM_SEEK_FROM_END;
            }
            FindOrCreateSeekedAnimationPlayer(clip, target, seek, 0, 0.0f, speed);
        } else {
            FindOrCreateSeekedAnimationPlayer(clip, target, ANIM_SEEK_RELATIVE, 0, 0.0f, self->clipSpeed);
        }
    }
    SendWalkersToTargets(self->owner->world, self->walkerTargetCount, self->walkerTargets, self->owner,
                         side == TRIGGER_SIDE_ON);
    if (self->sequenceId != OBJECT_ID_NONE && restored == 0) {
        StepSequence* sequence = (StepSequence*)FindNearestObjectById(self->owner->world, self->sequenceId, self->owner);
        switch (side) {
        case TRIGGER_SIDE_OFF: ResetStepSequence(sequence); break;
        case TRIGGER_SIDE_ON: TriggerStepSequence(sequence); break;
        }
    }
}

// Turns a trigger on: tells the owner's script, plays the sound, runs the on side and goes to done
// unless the trigger stays on; a persistent one is remembered in the flag table. Restored after a
// reload, it plays no sound.
void TurnTriggerOn(Trigger* self, s32 seekToEnd, s32 restored)
{
    if (restored != 0) {
        TriggerScriptEvent(self->owner, SCRIPT_EVENT_RESTORED, 0, NULL);
    } else {
        TriggerScriptEvent(self->owner, SCRIPT_EVENT_ACTIVATED, 0, NULL);
    }
    if (self->silent == 0 && restored == 0) {
        StartSoundEffect(TRIGGER_ON_SOUND, NULL, self->owner, NULL, SOUND_DEFAULT_FAR_RANGE,
                         SOUND_DEFAULT_NEAR_RANGE, 1.0f, 0.0f, 0.0f, NULL, NULL);
    }
    RunTriggerSide(self, TRIGGER_SIDE_ON, seekToEnd, restored);
    if (self->staysOn == 0) {
        SetTriggerMode(self, TRIGGER_MODE_DONE);
    }
    if (self->persistent != 0) {
        SetFlagTableBit(&g_flagTable, self->flagIndex);
    }
    self->owner->desc->sendNotification(self->owner, OBJECT_NOTIFY_TRIGGER_ON, self);
}

// Turns a trigger off: tells the owner's script and runs the off side.
void TurnTriggerOff(Trigger* self, s32 seekToEnd)
{
    TriggerScriptEvent(self->owner, SCRIPT_EVENT_DEACTIVATED, 0, NULL);
    RunTriggerSide(self, TRIGGER_SIDE_OFF, seekToEnd, 0);
    Collider* owner = self->owner;
    owner->desc->sendNotification(owner, OBJECT_NOTIFY_TRIGGER_OFF, self);
}

void InitSwitch(Switch* self)
{
    InitCollider(self);
    InitTrigger(&self->trigger);
}

void LoadSwitch(Switch* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    LoadTrigger(&self->trigger, self);
}

// Moves count items of an array to another place in it.
template <class T> static inline void MoveItems(T* dst, T* src, s32 count)
{
    MoveMemory(dst, src, count * sizeof(T));
}

// Adds a point marker's position to a slider's points: the marker of SWITCH_OFF_MARKER_ID goes
// first, as the off end, the others last.
void AddSwitchSlidePoint(Switch* self, BaseObject* marker, Vec4* position)
{
    s32 count = self->slidePointCount;
    s32 index;
    if (MatchesObjectId(marker, SWITCH_OFF_MARKER_ID)) {
        index = 0;
        if (count > 0) {
            // Bug: with two or more points already there, moves them up count places instead of one.
            MoveItems(&self->slidePoints[count], &self->slidePoints[0], count);
        }
    } else {
        index = count;
    }
    self->slidePoints[index] = *position;
    self->slidePointCount++;
}

// Adds a rotation marker's rotation to a lever's rotations, in the same order.
void AddSwitchLeverRotation(Switch* self, BaseObject* marker, Mat3* rotation)
{
    s32 count = self->leverRotationCount;
    s32 index;
    if (MatchesObjectId(marker, SWITCH_OFF_MARKER_ID)) {
        index = 0;
        if (count > 0) {
            MoveItems(&self->leverRotations[count], &self->leverRotations[0], count);
        }
    } else {
        index = count;
    }
    self->leverRotations[index] = *rotation;
    self->leverRotationCount++;
}

// Returns the address of a matrix's row i.
static inline Vec4* RowOf(Mat3* matrix, s32 i)
{
    return &matrix->r[i];
}

// Starts a switch, off. A slider takes its points from its point markers, held to its slide axis,
// and its limit normals along the line between the two ends. A lever takes its rotations from its
// rotation markers, and its limit normals from the rows of its two end rotations across the hinge
// axis. Any hook among its children is kept.
void StartSwitch(Switch* self)
{
    ListWalk frame(&self->children);
    Vec4 work;
    StartPlacedObject(self);
    StartTrigger(&self->trigger);
    SetSwitchMode(self, TRIGGER_MODE_OFF);
    s32 kind = self->kind;
    for (PlacedObject* child = (PlacedObject*)frame.Next(); child; child = (PlacedObject*)frame.Next()) {
        if (kind == SWITCH_KIND_SLIDER && IsObjectOfKind(child, CLASS_POINT_OBJECT)) {
            TransformPointBetweenFrames(self, self->parent, &((TransformObject*)child)->pos, &work);
            AddSwitchSlidePoint(self, child, &work);
        } else if (kind == SWITCH_KIND_LEVER && IsObjectOfKind(child, CLASS_TRANSFORM_OBJECT)
                   && !IsObjectOfKind(child, CLASS_AIM_SPOT)) {
            Mat3 rotation;
            TransformRotationBetweenFrames(self, self->parent, &((TransformObject*)child)->rot, &rotation);
            AddSwitchLeverRotation(self, child, &rotation);
            child->desc->removeFromParent(child);
        }
        if (IsObjectOfKind(child, CLASS_HOOK_SPOT)) {
            self->hook = (HookSpot*)child;
        }
    }
    switch (kind) {
    case SWITCH_KIND_SLIDER: {
        for (s32 i = 0; i < self->slidePointCount; i++) {
            Vu0::Q(work) = Vu0::Sub(Vu0::Q(self->slidePoints[i]), Vu0::Q(self->pos));
            ConstrainColliderVector(self, &self->linearAnchor, &work, &work, NULL);
            Vu0::Q(self->slidePoints[i]) = Vu0::Add(Vu0::Q(self->pos), Vu0::Q(work));
        }
        u128 span = Vu0::Sub(Vu0::Q(self->slidePoints[self->slidePointCount - 1]), Vu0::Q(self->slidePoints[0]));
        Vu0::Q(self->firstLimitNormal) = span;
        Vu0::Q(self->firstLimitNormal) = Vu0::DivX(span, Vu0::Length(span));
        Vu0::Q(self->secondLimitNormal) = Vu0::MulX(Vu0::Q(self->firstLimitNormal), Vu0::Scalar(-1.0f));
        break;
    }
    case SWITCH_KIND_LEVER: {
        Mat3 rows;
        Vec4 firstTip;
        Vec4 lastTip;
        Vec4 axis;
        s32 lastIndex = self->leverRotationCount - 1;
        TransformDirectionBetweenFrames(self->parent, self, &self->angularAnchor.axis, &axis);
        Vec4* firstDirection;
        Vec4* lastDirection;
        const Vec4* testAxis;
        // By the hinge axis (X, Y or else Z), the rows of the first and last rotations that are the
        // limit normals and the directions the lever points in, and the unit axis of the test point.
        if (axis.x > SWITCH_AXIS_PICK) {
            rows.r[0] = self->leverRotations[0].r[2];
            firstDirection = &self->leverRotations[0].r[1];
            testAxis = &g_unitYVector;
            lastDirection = RowOf(&self->leverRotations[lastIndex], 1);
            rows.r[1] = self->leverRotations[lastIndex].r[2];
        } else if (axis.y > SWITCH_AXIS_PICK) {
            rows.r[0] = self->leverRotations[0].r[0];
            firstDirection = &self->leverRotations[0].r[2];
            testAxis = &g_unitZVector;
            lastDirection = RowOf(&self->leverRotations[lastIndex], 2);
            rows.r[1] = self->leverRotations[lastIndex].r[0];
        } else {
            rows.r[0] = self->leverRotations[0].r[1];
            firstDirection = &self->leverRotations[0].r[0];
            testAxis = &g_unitXVector;
            lastDirection = RowOf(&self->leverRotations[lastIndex], 0);
            rows.r[1] = self->leverRotations[lastIndex].r[1];
        }
        if (self->parent) {
            rows.r[2] = self->pos;
        } else {
            rows.r[2] = self->worldPos;
        }
        CopyMemory(&self->firstLimitNormal, &rows, 2 * sizeof(Vec4));
        Vu0::Q(self->testPoint) = Vu0::MulX(Vu0::Q(*testAxis), Vu0::Scalar(SWITCH_TIP_LENGTH));
        Vu0::Q(firstTip) = Vu0::MulAddX(Vu0::Q(rows.r[2]), Vu0::Q(*firstDirection), Vu0::Scalar(SWITCH_TIP_LENGTH));
        Vu0::Q(lastTip) = Vu0::MulAddX(Vu0::Q(rows.r[2]), Vu0::Q(*lastDirection), Vu0::Scalar(SWITCH_TIP_LENGTH));

        // Turn the limit that faces toward the other one around.
        Vu0::Q(work) = Vu0::Sub(Vu0::Q(lastTip), Vu0::Q(firstTip));
        if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->secondLimitNormal), Vu0::Q(work))) > 0.0f) {
            Vu0::Q(self->secondLimitNormal) = Vu0::MulX(Vu0::Q(self->secondLimitNormal), Vu0::Scalar(-1.0f));
        } else {
            Vu0::Q(self->firstLimitNormal) = Vu0::MulX(Vu0::Q(self->firstLimitNormal), Vu0::Scalar(-1.0f));
        }
        break;
    }
    case SWITCH_KIND_PRESSURE_PLATE:
        break;
    }
}

// Copies a switch; the copy's trigger keeps its own flag-table index and belongs to the copy.
void CopySwitch(Switch* self, Switch* src)
{
    s32 ownFlagIndex = self->trigger.flagIndex;
    CopyCollider(self, src);
    self->trigger.flagIndex = ownFlagIndex;
    self->trigger.owner = self;
}

void SetSwitchMode(Switch* self, s32 mode)
{
    SetTriggerMode(&self->trigger, mode);
}

// Whether an object may press a pressure plate, by its id and then by its class. A list of what
// counts, when it has entries, takes the place of the list of what does not.
s32 PassesSwitchFilters(Switch* self, BaseObject* object)
{
    if (self->includedIdCount > 0) {
        s32 i;
        for (i = 0; i < self->includedIdCount; i++) {
            if (MatchesObjectId(object, self->includedIds[i]) != 0) {
                break;
            }
        }
        if (i >= self->includedIdCount) {
            return 0;
        }
    } else if (self->excludedIdCount > 0) {
        s32 i;
        for (i = 0; i < self->excludedIdCount; i++) {
            if (MatchesObjectId(object, self->excludedIds[i]) != 0) {
                break;
            }
        }
        if (i < self->excludedIdCount) {
            return 0;
        }
    }
    if (self->includedKindCount > 0) {
        s32 i;
        for (i = 0; i < self->includedKindCount; i++) {
            if (IsObjectOfKind(object, self->includedKinds[i])) {
                break;
            }
        }
        if (i >= self->includedKindCount) {
            return 0;
        }
    } else if (self->excludedKindCount > 0) {
        s32 i;
        for (i = 0; i < self->excludedKindCount; i++) {
            if (IsObjectOfKind(object, self->excludedKinds[i])) {
                break;
            }
        }
        if (i < self->excludedKindCount) {
            return 0;
        }
    }
    return 1;
}

// The distance FindNearestSwitchSlidePoint starts from (its x), farther than any point.
extern const Vec4 g_slidePointStartDistance = { F32_MAX, 0.0f, 0.0f, 0.0f };

// Returns the index of the slider's point nearest its position, or 0 when it has no points. Stores the distance to
// it when distance is not null.
s32 FindNearestSwitchSlidePoint(Switch* self, f32* distance)
{
    f32 best = g_slidePointStartDistance.x;
    s32 nearest;
    if (self->slidePointCount == 0) {
        return 0;
    }
    for (s32 i = self->slidePointCount - 1; i >= 0; i--) {
        f32 dist = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->slidePoints[i]), Vu0::Q(self->pos))));
        bool closer = dist < best;
        if (closer) {
            best = dist;
            nearest = i;
        }
    }
    if (distance) {
        *distance = best;
    }
    return nearest;
}

// Returns the index of the lever's rotation nearest its own, or 0 when it has no rotations. Stores the angle between
// them when angle is not null.
// Bug: a lever turned 90 degrees or more from every one of them gets an index that was never set.
s32 FindNearestSwitchLeverRotation(Switch* self, f32* angle)
{
    Mat3 product;
    f32 bestCosine = 0.0f;
    s32 bestIndex;

    if (self->leverRotationCount == 0) {
        return 0;
    }
    for (s32 i = self->leverRotationCount - 1; i >= 0; i--) {
        ComputeTurnBetweenRotations(&self->rot, &self->leverRotations[i], &product);
        f32 cosine = GetMatrixRotationCosine(&product);
        if (bestCosine < cosine) {
            bestCosine = cosine;
            bestIndex = i;
        }
    }
    if (angle) {
        *angle = Arccosine(bestCosine);
    }
    return bestIndex;
}

// Steps a switch: a slider or lever springs toward the end it is nearest, or toward the off end while
// it resets.
void StepSwitch(Switch* self, f32 dt)
{
    StepCollider(self, dt);
    switch (self->kind) {
    case SWITCH_KIND_SLIDER:
        if (self->slidePointCount != 0) {
            Vec4* target = self->slidePoints;
            if (self->trigger.mode != TRIGGER_MODE_RESETTING) {
                target += self->targetIndex;
            }
            SteerColliderTowardPosition(self, target, self->positionSpring->gains, &g_zeroVector,
                                        self->velocitySpring->gains, dt);
        }
        break;
    case SWITCH_KIND_LEVER:
        if (self->leverRotationCount != 0) {
            Mat3* target = self->leverRotations;
            if (self->trigger.mode != TRIGGER_MODE_RESETTING) {
                target += self->targetIndex;
            }
            SteerColliderTowardRotation(self, target, self->rotationSpring->gains, &g_zeroVector,
                                        self->spinSpring->gains, dt);
        }
        break;
    }
}

// Stops a slider or lever at its two ends: past a limit plane by more than SWITCH_WALL_SLACK, it is
// given a contact with no bounce along that limit's normal. A slider is measured by its position
// against planes through its end points, a lever by its test point against planes through its hinge.
// Replaces the contacts made the last time.
void RebuildSwitchLimitContacts(Switch* self)
{
    Vec4 limitPoints[2];
    Vec4 limitNormals[2];
    Vec4 testPos;
    Vec4* where;
    f32 firstAlong;         // where the switch is along each limit's normal ...
    f32 secondAlong;
    f32 firstLimit;         // ... and where the limit is
    f32 secondLimit;

    if (self->slidePointCount == 0 && self->leverRotationCount == 0) {
        return;
    }
    if (self->extraContacts) {
        FreePooledContactChain(self->world, self->extraContacts);
        self->extraContacts = NULL;
    }
    for (s32 i = 0; i < 2; i++) {
        if (i < self->slidePointCount) {
            TransformPointBetweenFrames(self->parent, NULL, &self->slidePoints[i], &limitPoints[i]);
        }
        TransformDirectionBetweenFrames(self->parent, NULL, &(&self->firstLimitNormal)[i], &limitNormals[i]);
    }
    if (self->kind == SWITCH_KIND_SLIDER) {
        // The two normals are opposite.
        where = &self->worldPos;
        firstAlong = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(self->worldPos), Vu0::Q(limitNormals[0])));
        firstLimit = Vu0::ToFloat(Vu0::Dot(Vu0::Q(limitPoints[0]), Vu0::Q(limitNormals[0])));
        secondLimit = Vu0::ToFloat(Vu0::Dot(Vu0::Q(limitPoints[1]), Vu0::Q(limitNormals[1])));
        secondAlong = -firstAlong;
    } else {
        TransformPointBetweenFrames(self, NULL, &self->testPoint, &testPos);
        where = &testPos;
        firstLimit = Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->worldPos), Vu0::Q(limitNormals[0])));
        secondLimit = Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->worldPos), Vu0::Q(limitNormals[1])));
        firstAlong = Vu0::ToFloat(Vu0::Dot(Vu0::Q(testPos), Vu0::Q(limitNormals[0])));
        secondAlong = Vu0::ToFloat(Vu0::Dot(Vu0::Q(testPos), Vu0::Q(limitNormals[1])));
    }
    f32 gap = firstAlong - firstLimit;
    if (gap < -SWITCH_WALL_SLACK) {
        BodyContact* contact = CreatePooledContact(self, NULL, where, &limitNormals[0], gap,
                                                   CONTACT_KIND_ONE_SIDED, NULL, NULL, &self->extraContacts);
        contact->bounce = 0.0f;
    } else {
        gap = secondAlong - secondLimit;
        if (gap < -SWITCH_WALL_SLACK) {
            BodyContact* contact = CreatePooledContact(self, NULL, where, &limitNormals[1], gap,
                                                       CONTACT_KIND_ONE_SIDED, NULL, NULL, &self->extraContacts);
            contact->bounce = 0.0f;
        }
    }
}

// Updates a switch: chooses its mode by its kind and where it stands. A done one resets after its
// duration, counted from when Sly lets go of its hook. A resetting one goes back to on, a slider or
// lever once it reaches the off end, without turning on again, and from there to off; a struck one
// goes straight to off.
void UpdateSwitch(Switch* self, f32 dt)
{
    UpdateCollider(self, dt);
    switch (self->trigger.mode) {
    case TRIGGER_MODE_DONE: {
        Player* player = g_player;
        if (player && player->state == PLAYER_STATE_SWING && player->swingHook == self->hook) {
            self->trigger.modeStartTime = g_gameTime;
        }
        f32 duration = self->trigger.duration;
        if (duration >= 0.0f && duration < g_gameTime - self->trigger.modeStartTime) {
            SetSwitchMode(self, TRIGGER_MODE_RESETTING);
        }
        break;
    }
    case TRIGGER_MODE_FROZEN:
        break;
    case TRIGGER_MODE_RESETTING: {
        s32 nextMode = TRIGGER_MODE_UNSET;
        switch (self->kind) {
        case SWITCH_KIND_SLIDER:
            if (!FindNearestSwitchSlidePoint(self, NULL)) {
                nextMode = TRIGGER_MODE_ON;
            }
            break;
        case SWITCH_KIND_LEVER:
            if (!FindNearestSwitchLeverRotation(self, NULL)) {
                nextMode = TRIGGER_MODE_ON;
            }
            break;
        case SWITCH_KIND_PRESSURE_PLATE:
        case SWITCH_KIND_HOOK:
            nextMode = TRIGGER_MODE_ON;
            break;
        case SWITCH_KIND_STRUCK:
            nextMode = TRIGGER_MODE_OFF;
            break;
        }
        if (nextMode != TRIGGER_MODE_UNSET) {
            SetSwitchMode(self, nextMode);
        }
        break;
    }
    case TRIGGER_MODE_OFF:
    case TRIGGER_MODE_ON: {
        s32 nextMode = self->trigger.mode;
        s32 kind = self->kind;
        switch (kind) {
        case SWITCH_KIND_STRUCK:
            break;
        case SWITCH_KIND_HOOK: {
            Player* player = g_player;
            nextMode = TRIGGER_MODE_OFF;
            if (player && player->state == PLAYER_STATE_SWING) {
                nextMode = player->swingHook == self->hook ? TRIGGER_MODE_ON : TRIGGER_MODE_OFF;
            }
            break;
        }
        case SWITCH_KIND_PRESSURE_PLATE: {
            Collider* root = self->body();
            ContactRow* row = root->contacts->head;
            nextMode = TRIGGER_MODE_OFF;
            for (; row; row = row->next) {
                BodyContact* contact = row->head;
                for (; contact; contact = contact->next) {
                    s32 side = contact->end[0].body != root;
                    if (contact->end[side].part == self && PassesSwitchFilters(self, contact->end[1 - side].body)) {
                        nextMode = TRIGGER_MODE_ON;
                        goto setMode;
                    }
                }
            }
            break;
        }
        default: {
            // A slider or lever switches when it reaches the other end.
            f32 nearness[2];        // the distance to the nearest point, the angle to the nearest rotation
            s32 index;
            s32 close;
            s32 mode = self->trigger.mode;
            nextMode = mode;
            if (kind == SWITCH_KIND_SLIDER) {
                index = FindNearestSwitchSlidePoint(self, &nearness[0]);
                close = nearness[0] < SWITCH_POINT_NEAR;
            } else {
                index = FindNearestSwitchLeverRotation(self, &nearness[1]);
                close = nearness[1] < SWITCH_ANGLE_NEAR;
            }
            if (close) {
                if (index == 0 && mode == TRIGGER_MODE_ON) {
                    nextMode = TRIGGER_MODE_OFF;
                } else if (index == 1 && mode == TRIGGER_MODE_OFF) {
                    nextMode = TRIGGER_MODE_ON;
                }
            }
            if (self->targetIndex != index) {
                ResetRootRestFrames(self);
                self->targetIndex = index;
            }
            break;
        }
        }
    setMode:
        SetSwitchMode(self, nextMode);
        break;
    }
    }
}

// Handles an attack on a switch, which turns a struck switch on.
s32 HandleSwitchObjectEvent(Switch* self, ObjectEvent* ev)
{
    s32 handled = HandleColliderObjectEvent(self, ev);
    if (handled != 0 && (ev->eventFlags & OBJECT_EVENT_FLAG_ABSORB) == 0 && self->kind == SWITCH_KIND_STRUCK
        && self->trigger.mode == TRIGGER_MODE_OFF) {
        SetSwitchMode(self, TRIGGER_MODE_ON);
    }
    return handled;
}

// Sets a trigger volume up: it stays where it is and nothing touches it.
void InitTriggerVolume(TriggerVolume* self)
{
    InitCollider(self);
    InitTrigger(&self->trigger);
    self->colliderFlags |= COLLIDER_FLAG_PART_UNTOUCHABLE;
    SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
}

// Loads a trigger volume; one that reports what is inside stays on while something is.
void LoadTriggerVolume(TriggerVolume* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    LoadTrigger(&self->trigger, self);
    if (self->reportsInside != 0) {
        self->trigger.staysOn = 1;
    }
}

// Starts a trigger volume, off, and finds the objects it watches; it watches Sly when it lists none.
void StartTriggerVolume(TriggerVolume* self)
{
    StartPlacedObject(self);
    StartTrigger(&self->trigger);
    SetTriggerVolumeMode(self, TRIGGER_MODE_OFF);
    for (s32 i = 0; i < self->watchedIdCount; i++) {
        PlacedObject* object = (PlacedObject*)FindNearestObjectById(self->world, self->watchedIds[i], self);
        if (object) {
            self->watchedObjects[self->watchedObjectCount++] = object;
        }
    }
    if (self->watchedIdCount == 0) {
        self->watchesPlayer = 1;
    }
}

// Copies a trigger volume; the copy's trigger keeps its own flag-table index and belongs to the
// copy.
void CopyTriggerVolume(TriggerVolume* self, TriggerVolume* src)
{
    s32 ownFlagIndex = self->trigger.flagIndex;
    CopyCollider(self, src);
    self->trigger.flagIndex = ownFlagIndex;
    self->trigger.owner = self;
}

void SetTriggerVolumeMode(TriggerVolume* self, s32 mode)
{
    SetTriggerMode(&self->trigger, mode);
}

// Updates a trigger volume: it is on while an object it watches is inside its sphere or its face
// tree. A done one goes back to on or off after its duration. One that reports what is inside keeps
// the objects and raises a script event when they change.
void UpdateTriggerVolume(TriggerVolume* self, f32 dt)
{
    PlacedObject* found[TRIGGER_VOLUME_OBJECT_CAPACITY];
    Vec4 pos;
    PlacedObject* candidate;
    UpdateCollider(self, dt);
    switch (self->trigger.mode) {
    case TRIGGER_MODE_DONE:
        if (self->trigger.duration >= 0.0f && self->trigger.duration < g_gameTime - self->trigger.modeStartTime) {
            if (self->turnsOnAgain != 0) {
                SetTriggerVolumeMode(self, TRIGGER_MODE_ON);
            } else {
                SetTriggerVolumeMode(self, TRIGGER_MODE_OFF);
            }
        }
        return;
    case TRIGGER_MODE_OFF:
    case TRIGGER_MODE_ON:
        break;
    case TRIGGER_MODE_FROZEN:
    default:
        return;
    }
    s32 foundCount = 0;
    s32 anyInside = 0;
    if (self->watchesPlayer != 0) {
        candidate = GetActiveControllable();
        if (candidate) {
            self->watchedObjects[0] = candidate;
            self->watchedObjectCount = 1;
        } else {
            self->watchedObjectCount = 0;
        }
    }
    for (s32 i = 0; i < self->watchedObjectCount; i++) {
        candidate = self->watchedObjects[i];
        if (candidate->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            pos = candidate->worldPos;
        } else if (IsObjectOfKind(candidate, CLASS_CAMERA)) {
            pos = ((TransformObject*)candidate)->pos;
        } else if (IsObjectOfKind(candidate, CLASS_POINT_OBJECT)) {
            ConvertPositionToWorld(candidate, &pos);
        } else if (IsObjectOfKind(candidate, CLASS_TRANSFORM_OBJECT)) {
            GetObjectWorldPosition(candidate, &pos);
        }
        s32 inside = 0;
        if (((self->colliderFlags & COLLIDER_FLAG_SPHERE) && Vu0::Distance(pos, self->worldPos) < self->sphereRadius)
            || (self->tree.nodes && FindFaceTreeNodeForPoint(&pos, self->tree.nodes) != 0)) {
            inside = 1;
        }
        if (inside) {
            anyInside = 1;
            if (self->reportsInside == 0) {
                break;
            }
            if (IsObjectAttached(candidate)) {
                found[foundCount++] = candidate;
            }
        }
    }
    if (self->reportsInside != 0) {
        s32 changed = 0;
        if (self->insideCount != foundCount) {
            changed = 1;
        } else {
            for (s32 i = 0; i < foundCount; i++) {
                if (found[i] != self->inside[i]) {
                    changed = 1;
                    break;
                }
            }
        }
        if (changed) {
            self->insideCount = foundCount;
            CopyMemory(self->inside, found, foundCount * sizeof(found[0]));
            TriggerScriptEvent(self, SCRIPT_EVENT_INSIDE_CHANGED, 0, NULL);
        }
    }
    SetTriggerVolumeMode(self, anyInside ? TRIGGER_MODE_ON : TRIGGER_MODE_OFF);
}

// Lists the objects inside a trigger volume for a script. Returns 0 when the list takes no more.
s32 ListTriggerVolumeInside(TriggerVolume* self, ScriptListBuilder* builder)
{
    for (s32 i = 0; i < self->insideCount; i++) {
        if (AppendValueToScriptList(builder, &self->inside[i]) == 0) {
            return 0;
        }
    }
    return 1;
}

// The property setters that add the id of a clip to what a trigger plays on turning on or off.
void AddTriggerOnClipId(Trigger* trigger, Collider* owner, s32 id)
{
    AddTriggerClipId(&trigger->sides[TRIGGER_SIDE_ON].ids, id);
}

void AddSwitchOnClipId(Switch* self, s32 id)
{
    AddTriggerOnClipId(&self->trigger, self, id);
}

void AddTriggerVolumeOnClipId(TriggerVolume* self, s32 id)
{
    AddTriggerOnClipId(&self->trigger, self, id);
}

void AddTriggerOffClipId(Trigger* trigger, Collider* owner, s32 id)
{
    AddTriggerClipId(&trigger->sides[TRIGGER_SIDE_OFF].ids, id);
}

void AddSwitchOffClipId(Switch* self, s32 id)
{
    AddTriggerOffClipId(&self->trigger, self, id);
}

void AddTriggerVolumeOffClipId(TriggerVolume* self, s32 id)
{
    AddTriggerOffClipId(&self->trigger, self, id);
}

// The property setters of a pressure plate's filters (PassesSwitchFilters).
void AddSwitchIncludedId(Switch* self, s32 id)
{
    self->includedIds[self->includedIdCount++] = id;
}

void AddSwitchExcludedId(Switch* self, s32 id)
{
    self->excludedIds[self->excludedIdCount++] = id;
}

void AddSwitchIncludedKind(Switch* self, s32 kind)
{
    self->includedKinds[self->includedKindCount++] = kind;
}

void AddSwitchExcludedKind(Switch* self, s32 kind)
{
    self->excludedKinds[self->excludedKindCount++] = kind;
}

// Adds an object to the ones a trigger volume watches.
void AddTriggerVolumeWatchedId(TriggerVolume* self, s32 id)
{
    self->watchedIds[self->watchedIdCount++] = id;
}

// The setters, for scripts and level data, of a walker the switch or trigger volume drives
// (SetTriggerWalkerTarget).
void SetSwitchWalkerTarget(Switch* self, s32 isOn, s32 id, s32 graphId, s32 state)
{
    SetTriggerWalkerTarget(&self->trigger, isOn, id, graphId, state);
}

void SetTriggerVolumeWalkerTarget(TriggerVolume* self, s32 isOn, s32 id, s32 graphId, s32 state)
{
    SetTriggerWalkerTarget(&self->trigger, isOn, id, graphId, state);
}
