// SPDX-License-Identifier: CC0-1.0
// The dart (Dart, dart.h) and the dart shooter that fires it (DartShooter, breakable.h).
#include "barrel.h"
#include "common.h"
#include "game_clock.h"
#include "hit_kind.h"
#include "player_state.h"
#include "dart.h"
#include "effect_spawner.h"
#include "class_id.h"
#include "object_event.h"
#include "breakable.h"
#include "object_link.h"
#include "list_iter.h"
#include "pose_source.h"
#include "world.h"
#include "controllable.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/effect_spawner.h"
#include "functions/main_loop.h"
#include "functions/matrix.h"
#include "functions/pad_input.h"
#include "functions/explosive_hat.h"
#include "functions/object_list.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/state_walker.h"
#include "functions/switch.h"
#include "functions/sneak_targets.h"
#include "functions/world.h"
#include "functions/dart.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "math_constants.h"
#include "object_message.h"
#include "rat.h"
#include "sound_effect.h"
#include "scalar_math.h"
#include "object_finder.h"
#include "level_data_ids.h"
#include "state_walker.h"

#define DART_SOUND_LAND 0x33            // a dart strikes something
#define DART_SOUND_STICK 0x34           // a dart sticks in a barrel
#define DART_RUMBLE_STICK 4             // the pad pattern as one sticks in Sly's barrel
#define DART_MAX_LEAD_TIME 0.25f        // how far ahead in time a dart aims at most
#define DART_RAT_AIM_HEIGHT 15.0f       // how far above a rat it aims

void InitDart(Dart* self)
{
    InitCollider(self);
    SetDartState(self, DART_STATE_NONE);
}

// Takes the dart out of the queue. Under a barrel it is stuck there, so nothing touches it.
void RegisterDart(Dart* self)
{
    RegisterCollider(self);
    if (IsInList(&self->world->darts, self)) {
        RemoveFromList(&self->world->darts, self);
    }
    if (self->parent && IsObjectOfKind(self->parent, CLASS_BARREL)) {
        self->colliderFlags |= COLLIDER_FLAG_PART_UNTOUCHABLE;
    } else {
        self->colliderFlags &= ~COLLIDER_FLAG_PART_UNTOUCHABLE;
    }
}

// A dart that leaves the world goes back to the queue.
void ReturnDartToQueue(Dart* self)
{
    RemoveObjectFromParentList(self);
    AppendToList(&self->world->darts, self);
    SetDartState(self, DART_STATE_FREE);
}

// Copies the dart, keeping its own link in the queue.
void CopyDart(Dart* self, Dart* src)
{
    ListLink link = self->dartLink;
    CopyCollider(self, src);
    self->dartLink = link;
}

void LoadDart(Dart* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    FindOrGroupTriggeredEffects(&self->landEffect, self);
}

void HandleDartNotification(Dart* self, s32 kind, void* arg)
{
    HandlePlacedObjectNotification(self, kind, arg);
    if (kind == OBJECT_NOTIFY_ANIMATION_STOPPED && arg == self->landingPlayer) {
        self->landingPlayer = NULL;
        SetDartState(self, DART_STATE_LANDED);
    }
}

void StartDart(Dart* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_dartLinks), g_dartLinks);
}

void UpdateDart(Dart* self, f32 dt)
{
    UpdateCollider(self, dt);
    switch (self->state) {
    case DART_STATE_FREE:
    case DART_STATE_HELD:
    case DART_STATE_SETTLING:
    case DART_STATE_FADING:
        break;
    case DART_STATE_FLYING:
        UpdateFlyingDart(self, dt);
        break;
    case DART_STATE_LANDED:
        if (self->fadeDelay < g_gameClock.time - self->stateStart) {
            if (!g_player || self->parent != g_player->barrel) {
                SetDartState(self, DART_STATE_FADING);
            }
        }
        break;
    }
}

void SetDartState(Dart* self, s32 state)
{
    if (self->state != state) {
        if (self->state == DART_STATE_FLYING) {
            self->flightTarget = NULL;
            self->flightTime = 0.0f;
            self->aimHeight = 0.0f;
            self->shooter = NULL;
        }
        self->state = state;
        self->stateStart = g_gameClock.time;
        if (state == DART_STATE_FADING) {
            FadeOutPlacedObject(self, self->fadeOutTime);
        }
    }
}

// The hit callback of a dart: throws whoever it strikes up and along its flight.
void KnockBackFromDart(PlacedObject* dart, PlacedObject* receiver)
{
    Vec4 away = dart->velocity;
    away.z = 0.0f;
    Vec4 push;
    Vu0::Set(away, Vu0::NormalizeOr(Vu0::Vec::Of(away), Vu0::Vec::Of(g_unitXVector)));
    Vu0::Q(push) = Vu0::MulXSum(Vu0::Q(away), Vu0::LoadScalar(g_dartKnockbackSpeed),
                                Vu0::Q(g_unitZVector), Vu0::LoadScalar(g_dartKnockbackLift));
    receiver->descriptor()->setVelocity(receiver, &push);
    if (IsObjectOfKind(receiver, CLASS_PLAYER)) {
        SetPlayerState((Player*)receiver, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
    }
}

// Flies the dart at its target, or deals with what it touched. It hits Sly unless he is in a barrel,
// sticks in a barrel, knocks out a dart already stuck there and flies on, and hits anything else.
void UpdateFlyingDart(Dart* self, f32 dt)
{
    typedef Vu0::Vec Vec;
    Collider* touched = FindContactingPart(self);
    if (touched) {
        s32 lands = 1;
        if (touched == g_player && (g_player->state != PLAYER_STATE_CONTEXT
                                    || g_player->contextMode != PLAYER_CONTEXT_MODE_BARREL)) {
            HitRequest request;
            InitHitRequest(&request, HIT_KIND_KNOCKBACK, self);
            request.onHit = (HitReactionFn)KnockBackFromDart;
            g_player->descriptor()->applyHit(g_player, &request);
        } else if (IsObjectOfKind(touched, CLASS_BARREL)) {
            PlaySoundEffect(DART_SOUND_STICK);
            if (g_player && g_player->barrel == touched) {
                StartPadRecordPattern(&g_padRecord, DART_RUMBLE_STICK, 0.25f);
            }
            // A full barrel loses its oldest dart.
            if (CountDartsInBarrel(touched) >= ((Barrel*)touched)->maxDarts) {
                Dart* oldest = FindEarliestDartInBarrel(touched);
                if (oldest) {
                    SetDartState(oldest, DART_STATE_FADING);
                }
            }
            self->desc->reparent(self, touched);
            self->descriptor()->setVelocity(self, &g_zeroVector);
            self->descriptor()->setSpin(self, &g_zeroVector);
            SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
            SetDartState(self, DART_STATE_LANDED);
            if (self->landingClip) {
                CreateAnimationPlayerForObject(self->landingClip, self, 0.0f, 1.0f, 0, &self->landingPlayer);
                if (self->landingPlayer) {
                    SetDartState(self, DART_STATE_SETTLING);
                }
            }
            lands = 0;
        } else if (IsObjectOfKind(touched, CLASS_DART)) {
            switch (((Dart*)touched)->state) {
            case DART_STATE_FREE:
            case DART_STATE_HELD:
            case DART_STATE_FLYING:
                break;
            case DART_STATE_SETTLING:
            case DART_STATE_LANDED:
            case DART_STATE_FADING:
                lands = 0;
                touched->desc->reparent(touched, NULL);
                touched->desc->removeFromParent(touched);
                break;
            }
        } else {
            ObjectEvent event;
            event.Clear();
            event.target = touched;
            event.pos = self->worldPos;
            event.velocity = self->velocity;
            event.source = self;
            DeliverObjectEvent(&event, 0, NULL);
        }
        if (lands) {
            PlaySoundEffect(DART_SOUND_LAND);
            BaseObject* effect = self->landEffect;
            if (effect) {
                ObjectMessage message;
                message.flags = SPAWN_MESSAGE_POINT;
                message.point = self->worldPos;
                effect->desc->receiveMessage(effect, &message);
            } else {
                SpawnSmokePuff(&self->worldPos, self->landEffectPercent);
            }
            self->desc->reparent(self, NULL);
            self->desc->removeFromParent(self);
        }
        return;
    }
    if (g_player && g_player->state == PLAYER_STATE_HURT) {
        return;
    }
    // Fly at where the target will be when the dart gets there.
    Vec4 aimPoint;
    Vec4 velocity;
    Mat3 facing;
    aimPoint = self->flightTarget->worldPos;
    aimPoint.z += self->aimHeight;
    f32 leadTime = Vu0::Distance(aimPoint, self->worldPos) / self->flightSpeed;
    leadTime = ClampBetween(leadTime, 0.0f, DART_MAX_LEAD_TIME);
    ComputeObjectFrameAhead(self->flightTarget, NULL, leadTime, &aimPoint, NULL, NULL, NULL);
    aimPoint.z += self->aimHeight;
    u128 speed = Vu0::LoadScalar(self->flightSpeed);
    Vu0::Set(velocity, Vu0::MulX(Vu0::NormalizeOr(Vu0::Sub(Vec::Of(aimPoint), Vec::Of(self->worldPos)),
                                                  Vec::Of(g_zeroVector)).q, speed));
    self->descriptor()->setVelocity(self, &velocity);
    BuildBasisFromX(&velocity, &facing);
    self->descriptor()->setRotation(self, &facing);
}

void InitDartShooter(DartShooter* self)
{
    InitStrikeBreakable(self);
    self->templateDartId = OBJECT_ID_NONE;
}

// When the shooter comes back to rest its launcher returns to its place or, if the shooter is broken, its
// walker is destroyed.
void HandleDartShooterNotification(DartShooter* self, s32 kind, void* arg)
{
    s32 key;

    HandlePlacedObjectNotification(self, kind, arg);
    if (kind == OBJECT_NOTIFY_WALKER_EDGE_STARTED && arg == self->walker) {
        GetStateWalkerTargetKey((StateWalker*)arg, &key);
        if (key == DART_SHOOTER_KEY_IDLE) {
            if (self->broken != 0) {
                DestroyStateWalker(self->walker);
                self->walker = NULL;
            } else {
                self->launcher->targetAimSource->hold = 1;
                self->launcher->targetAimSource->hasTarget = 0;
                self->launcher->descriptor()->setPosition(self->launcher, &self->launcher->initialPos);
                self->launcher->descriptor()->setRotation(self->launcher, &self->launcher->initialRot);
                self->launcherMount->descriptor()->setRotation(self->launcherMount, &self->launcherMount->initialRot);
            }
        }
    }
}

// Looks up the rats the shooter watches.
void PostLoadDartShooter(DartShooter* self)
{
    PostLoadPlacedObject(self);
    for (s32 i = 0; i < self->ratIdCount; i++) {
        BaseObject* rat = FindNearestObjectById(self->world, self->ratIds[i], self);
        if (rat && IsObjectOfKind(rat, CLASS_RAT)) {
            self->rats[self->ratCount++] = (Rat*)rat;
        }
    }
}

// Aims the shooter at Sly's rig. Queued by StartDartShooter, to run once Sly is in the world.
void TargetPlayerWithDartShooter(DartShooter* self)
{
    if (g_player) {
        self->playerRig = g_player->bodyRoot;
    }
}

// Puts the shooter's darts in the world's queue: its own dart and dartCount - 1 copies.
void StartDartShooter(DartShooter* self)
{
    StartBreakable(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_dartShooterLinks), g_dartShooterLinks);
    self->launcher->targetAimSource->hold = 1;
    PlacedObject* original = (PlacedObject*)FindDescendantById(self->world, self->templateDartId, self);
    self->heldPos = original->initialPos;
    self->heldRot = original->initialRot;
    self->heldParent = original->parent;
    for (s32 made = 1; made < self->dartCount; made++) {
        BaseObject* copy = CreateObjectCopy(original, original->world, NULL);
        if (copy->desc->postLoad) {
            copy->desc->postLoad(copy);
        }
        copy->desc->start(copy);
        copy->desc->removeFromParent(copy);
    }
    original->desc->reparent(original, NULL);
    original->desc->removeFromParent(original);
    AppendQueuedCall(self->world, (QueuedCallFn)TargetPlayerWithDartShooter, self, 0, 0);
    self->walker = CreateStateWalker(self->stateGraph, self, DART_SHOOTER_KEY_IDLE, ANIMATION_PLAYER_FOLLOW_CURVES);
}

// Picks what the shooter does next each time its walker comes to rest. Sly, when in range, comes before
// the rats.
void UpdateDartShooter(DartShooter* self, f32 dt)
{
    s32 current;
    s32 next;
    UpdateBreakable(self, dt);
    if (self->broken == 0 && self->playerRig && self->walker) {
        GetStateWalkerCurrentKey(self->walker, &current);
        GetStateWalkerTargetKey(self->walker, &next);
        if (next == STATE_WALKER_KEY_NONE) {
            next = current;
        }
        if (current == next) {
            switch (current) {
            case DART_SHOOTER_KEY_IDLE:
                if (self->playerInRange != 0) {
                    next = DART_SHOOTER_KEY_AIM_AT_SLY;
                } else if (self->ratsInRangeCount > 0) {
                    next = DART_SHOOTER_KEY_AIM_AT_RAT;
                }
                break;
            case DART_SHOOTER_KEY_AIM_AT_SLY:
                if (self->playerInRange == 0) {
                    if (self->ratsInRangeCount > 0) {
                        next = DART_SHOOTER_KEY_AIM_AT_RAT;
                    } else {
                        next = DART_SHOOTER_KEY_IDLE;
                    }
                } else {
                    UpdateDartShooterAim(self, &next);
                }
                break;
            case DART_SHOOTER_KEY_AIM_AT_RAT:
                if (self->playerInRange != 0) {
                    next = DART_SHOOTER_KEY_AIM_AT_SLY;
                } else if (self->ratsInRangeCount <= 0) {
                    next = DART_SHOOTER_KEY_IDLE;
                } else {
                    UpdateDartShooterAim(self, &next);
                }
                break;
            case DART_SHOOTER_KEY_FIRE_AT_SLY:
                FireHeldDart(self);
                next = DART_SHOOTER_KEY_AIM_AT_SLY;
                break;
            case DART_SHOOTER_KEY_FIRE_AT_RAT:
                FireHeldDart(self);
                next = DART_SHOOTER_KEY_AIM_AT_RAT;
                break;
            }
            if (next != current) {
                SetDartShooterKey(self, next);
            }
        }
    }
}

// The contact filter: returns 1 for the shooter's own darts, which it does not touch.
s32 TestDartShooterIgnoresContact(DartShooter* self, Collider* other)
{
    if (IsObjectOfKind(other, CLASS_DART) && ((Dart*)other)->shooter == self) {
        return 1;
    }
    return TestCollidersIgnoreContact(self, other);
}

// Breaks the shooter: its dart goes back to the queue, and it closes and stops aiming.
void BreakDartShooter(DartShooter* self)
{
    s32 key;

    if (self->heldDart) {
        self->heldDart->desc->reparent(self->heldDart, NULL);
        self->heldDart->desc->removeFromParent(self->heldDart);
    }
    if (self->walker) {
        TeleportStateWalker(self->walker, DART_SHOOTER_KEY_IDLE);
        GetStateWalkerCurrentKey(self->walker, &key);
        if (key == DART_SHOOTER_KEY_IDLE) {
            DestroyStateWalker(self->walker);
            self->walker = NULL;
        }
    }
    TargetAimPoseSource* aim = self->launcher->targetAimSource;
    aim->vt->release(aim, RELEASE_CONSTRAIN_ALL);
    BreakOpen(self);
}

// Sends the shooter's walker to a key. A shooter that starts to aim may fire at once; one that
// has just fired waits out its delay.
void SetDartShooterKey(DartShooter* self, s32 key)
{
    s32 current;

    GetStateWalkerTargetKey(self->walker, &current);
    if (current == STATE_WALKER_KEY_NONE) {
        GetStateWalkerCurrentKey(self->walker, &current);
    }
    if (key == current) {
        return;
    }
    if (current == DART_SHOOTER_KEY_IDLE) {
        self->launcher->targetAimSource->hold = 0;
    }
    switch (key) {
    case DART_SHOOTER_KEY_AIM_AT_SLY:
    case DART_SHOOTER_KEY_AIM_AT_RAT:
        self->launcher->targetAimSource->hasTarget = (key == DART_SHOOTER_KEY_AIM_AT_RAT);
        if (current != DART_SHOOTER_KEY_FIRE_AT_SLY && current != DART_SHOOTER_KEY_FIRE_AT_RAT) {
            self->lastAcquireTime = 0.0f;
        }
        break;
    }
    SetStateWalkerTarget(self->walker, key);
}

// Keeps aiming at Sly or at a rat in range, and turns *key to the matching firing key once the delay
// between darts is over and one is loaded.
void UpdateDartShooterAim(DartShooter* self, s32* key)
{
    if (*key == DART_SHOOTER_KEY_AIM_AT_SLY) {
        self->launcher->targetAimSource->hasTarget = 0;
        if (self->fireDelay < g_gameClock.time - self->lastAcquireTime && AcquireDart(self)) {
            *key = DART_SHOOTER_KEY_FIRE_AT_SLY;
        }
        return;
    }
    if (!self->targetRat || !IsObjectAttached(self->targetRat)
        || self->targetRat->state == RAT_STATE_CAUGHT || self->targetRat->state == RAT_STATE_HIDDEN) {
        self->targetRat = FindRatInRange(self);
    }
    if (!self->targetRat) {
        return;
    }
    AssignAimTarget(self->launcher->targetAimSource, self->targetRat, &g_zeroVector);
    if (self->fireDelay < g_gameClock.time - self->lastAcquireTime && AcquireDart(self)) {
        *key = DART_SHOOTER_KEY_FIRE_AT_RAT;
    }
}

// Loads the first free dart. When none is free it fades the oldest stuck one, to be loaded once it has
// gone. Returns whether a dart is loaded.
s32 AcquireDart(DartShooter* self)
{
    if (self->heldDart) {
        return 1;
    }
    if (self->fadingDart && self->fadingDart->state != DART_STATE_FADING) {
        self->fadingDart = NULL;
    }
    if (IsListEmpty(&self->world->darts) || self->fadingDart) {
        FreeEarliestStuckDart(self);
        return 0;
    }
    Dart* dart = (Dart*)self->world->darts.head;
    dart->shooter = self;
    dart->desc->addToParent(dart);
    dart->desc->reparent(dart, self->heldParent);
    SetColliderAnchors(dart, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
    dart->descriptor()->setPosition(dart, &self->heldPos);
    dart->descriptor()->setRotation(dart, &self->heldRot);
    dart->descriptor()->setVelocity(dart, &g_zeroVector);
    dart->descriptor()->setSpin(dart, &g_zeroVector);
    SetDartState(dart, DART_STATE_HELD);
    self->heldDart = dart;
    self->lastAcquireTime = g_gameClock.time;
    return 1;
}

// Fires the loaded dart at Sly or the rat aimed at, ahead of him by his motion over the dart's flight.
void FireHeldDart(DartShooter* self)
{
    Vec4 aimPoint;
    Vec4 toAim;
    Vec4 targetVelocity;
    Vec4 lead;
    Vec4 velocity;
    Mat3 facing;
    void* args[1];
    PlacedObject* target;
    f32 height;
    if (self->targetRat && self->launcher->targetAimSource->hasTarget != 0) {
        if (!IsObjectAttached(self->targetRat) || self->targetRat->state == RAT_STATE_CAUGHT
            || self->targetRat->state == RAT_STATE_HIDDEN) {
            self->targetRat = NULL;
            return;
        }
        height = DART_RAT_AIM_HEIGHT;
        target = self->targetRat;
    } else {
        target = self->playerRig;
        height = self->fireHeight;
    }
    Dart* dart = self->heldDart;
    self->targetRat = NULL;
    self->heldDart = NULL;
    dart->desc->reparent(dart, NULL);
    SetColliderAnchors(dart, ANCHOR_FREE, NULL, ANCHOR_FREE, NULL);
    if (dart->restPoseSource) {
        PoseSource* restPose = dart->restPoseSource;
        restPose->vt->release(restPose, RELEASE_CONSTRAIN_ALL);
    }
    aimPoint = target->worldPos;
    aimPoint.z += height;
    Vu0::Q(toAim) = Vu0::Sub(Vu0::Q(aimPoint), Vu0::Q(dart->worldPos));
    BuildBasisFromX(&toAim, &facing);
    dart->descriptor()->setRotation(dart, &facing);
    dart->flightTime = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(toAim))) / dart->flightSpeed;
    TransformDirectionBetweenFrames(target->root, NULL, &target->root->velocity, &targetVelocity);
    Vu0::Q(lead) = Vu0::MulX(Vu0::Q(targetVelocity), Vu0::LoadScalar(dart->flightTime));
    Vu0::Q(aimPoint) = Vu0::Add(Vu0::Q(aimPoint), Vu0::Q(lead));
    Vu0::Q(toAim) = Vu0::Sub(Vu0::Q(aimPoint), Vu0::Q(dart->worldPos));
    dart->flightTime = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(toAim))) / dart->flightSpeed;
    Vu0::Q(toAim) = Vu0::DivX(Vu0::Q(toAim), Vu0::Length(Vu0::Q(toAim)));
    Vu0::Q(velocity) = Vu0::MulX(Vu0::Q(toAim), Vu0::LoadScalar(dart->flightSpeed));
    dart->descriptor()->setVelocity(dart, &velocity);
    SetDartState(dart, DART_STATE_FLYING);
    dart->flightTarget = (Collider*)target;
    dart->aimHeight = height;
    SpawnSmokePuff(&dart->worldPos, dart->fireEffectPercent);
    args[0] = &dart;
    TriggerScriptEvent(self, SCRIPT_EVENT_LAUNCHED, 1, args);
}

// Fades the dart that has been stuck in a barrel longest, for the shooter to load.
void FreeEarliestStuckDart(DartShooter* self)
{
    ListFrame frame;
    if (self->fadingDart) {
        return;
    }
    Barrel* barrel = (Barrel*)g_barrelList.head;
    Dart* earliest = NULL;
    f32 earliestTime = F32_MAX;
    while (barrel) {
        Dart* candidate = FindEarliestDartInBarrel(barrel);
        barrel = (Barrel*)barrel->listLink.next;
        if (candidate && candidate->stateStart < earliestTime) {
            earliest = candidate;
            earliestTime = candidate->stateStart;
        }
    }
    if (earliest) {
        SetDartState(earliest, DART_STATE_FADING);
        self->fadingDart = earliest;
    }
}

// Returns the first rat in range that can be shot at, or null.
Rat* FindRatInRange(DartShooter* self)
{
    for (s32 i = 0; i < self->ratsInRangeCount; ++i) {
        Rat* rat = self->ratsInRange[i];
        if (!IsObjectAttached(rat)) {
            continue;
        }
        if (rat->state == RAT_STATE_CAUGHT) {
            continue;
        }
        if (rat->state == RAT_STATE_HIDDEN) {
            continue;
        }
        return rat;
    }
    return NULL;
}

// Adds a rat, by its id, to those the shooter watches.
void AddDartShooterRatId(DartShooter* self, s32 ratId)
{
    u32 count = self->ratIdCount;
    if (count < DART_SHOOTER_RAT_CAPACITY) {
        self->ratIds[count] = ratId;
        self->ratIdCount = count + 1;
    }
}

// Forgets who is in range, before the script reports it again.
void ClearDartShooterRange(DartShooter* self)
{
    self->ratsInRangeCount = 0;
    self->playerInRange = 0;
}

// Notes Sly or one of the watched rats as in range.
void NoteObjectInDartShooterRange(DartShooter* self, BaseObject* object)
{
    if (IsObjectOfKind(object, CLASS_PLAYER)) {
        self->playerInRange = 1;
        return;
    }
    if (!IsObjectOfKind(object, CLASS_RAT)) {
        return;
    }
    s32 found = 0;
    for (s32 i = 0; i < self->ratCount; i++) {
        if (self->rats[i] == object) {
            found = 1;
            break;
        }
    }
    if (found) {
        u32 count = self->ratsInRangeCount;
        if (count < DART_SHOOTER_RAT_CAPACITY) {
            self->ratsInRange[count] = (Rat*)object;
            self->ratsInRangeCount = count + 1;
        }
    }
}

ObjectLink g_dartLinks[1] = { { OBJECT_LINK_OPTIONAL, DART_LANDING_CLIP, offsetof(Dart, landingClip) } };
f32 g_dartKnockbackSpeed = 500.0f;
f32 g_dartKnockbackLift = 800.0f;
ObjectLink g_dartShooterLinks[3] = {
    { OBJECT_LINK_NO_START, DART_SHOOTER_LAUNCHER_ID, offsetof(DartShooter, launcher) },
    { OBJECT_LINK_NO_START, DART_SHOOTER_MOUNT_ID, offsetof(DartShooter, launcherMount) },
    { 0, DART_SHOOTER_GRAPH_ID, offsetof(DartShooter, stateGraph) },
};
