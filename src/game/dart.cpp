// SPDX-License-Identifier: CC0-1.0
// The darts (class 0x46) and the dart shooters (class 0x23) that fire them from the world's shared
// queue at Sly or at the rats scripts report in range, with their link tables and launch speeds.
// A dart knocks Sly back unless he is in a barrel (class 0x3A), sticks in a barrel and fades,
// like the darts of the game's booby-trapped rugs and dart shooters [inference: from behavior].
// Its name is ours, after its first class.
#include "barrel.h"
#include "common.h"
#include "game_clock.h"
#include "hit_kind.h"
#include "player_state.h"
#include "dart.h"
#include "class_id.h"
#include "object_event.h"
#include "masked_collider.h"
#include "object_link.h"
#include "list_iter.h"
#include "attachment.h"
#include "globals.h"
#include "world.h"
#include "switched_collider.h"
#include "pad_record.h"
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
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/switch.h"
#include "functions/target_lists.h"
#include "functions/world.h"
#include "math_constants.h"
#include "object_message.h"
#include "rat.h"

// The keys of a dart shooter's state walker (DartShooter::walker).
enum {
    SHOOTER_KEY_IDLE = 0x2B7,           // nothing to aim at; the aim part rests at its initial pose
    SHOOTER_KEY_AIM_AT_SLY = 0x2B8,     // Sly is near: aims at him
    SHOOTER_KEY_AIM_AT_RAT = 0x2B9,     // aims at a rat in range
    SHOOTER_KEY_THROW_AT_SLY = 0x2BA,   // throws, then back to SHOOTER_KEY_AIM_AT_SLY
    SHOOTER_KEY_THROW_AT_RAT = 0x2BB,   // throws, then back to SHOOTER_KEY_AIM_AT_RAT
};

#define DART_SOUND_LAND 0x33            // a thrown dart lands
#define DART_SOUND_CAUGHT 0x34          // a dart sticks in a barrel
#define DART_RUMBLE_CAUGHT 4            // the pad pattern when a dart sticks in the barrel Sly is in
#define DART_LAND_EVENT_KIND 4          // the flags of the landing message: its point (SlotMessage::vb)
#define DART_MAX_LEAD_TIME 0.25f        // a thrown dart aims at most this far ahead of its target
#define SHOOTER_RAT_THROW_HEIGHT 15.0f  // the height above an aimed rat a throw goes to
#define SHOOTER_MAX_ITEMS 8             // itemIds, items and collected hold at most this many

// This file's data, defined at its end.
extern ObjectLink g_dartLinks[1];
extern ObjectLink g_takerLinks[3];
extern f32 g_launchHorizontalSpeed;
extern f32 g_launchLiftSpeed;

// This file's functions, called before their definitions.
void UpdateThrownDart(Dart* self, f32 dt);
void SetDartShooterWalkerState(DartShooter* self, s32 code);
void UpdateDartShooterAim(DartShooter* self, s32* state);
s32 AcquireDart(DartShooter* self);
void ThrowHeldDart(DartShooter* self);
void SelectEarliestDart(DartShooter* self);
Rat* FindFirstAttachedRat(DartShooter* self);

// Class 0x46's init method: sets up the collider with no state yet.
void InitDart(Dart* self)
{
    InitCollider(self);
    SetDartState(self, DART_STATE_NONE);
}

// Class 0x46's register method: takes the object out of the world's free queue as it enters a
// parent, registers it as a collider and marks whether it rests on a barrel.
void RemoveFromWorldQueue(Dart* self)
{
    RegisterCollider(self);
    if (IsInList(&self->world->darts, self)) RemoveFromList(&self->world->darts, self);
    if (self->parent != NULL && IsObjectOfKind(self->parent, CLASS_BARREL) != 0) {
        self->colliderFlags |= COLLIDER_FLAG_PART_UNTOUCHABLE;
    } else {
        self->colliderFlags &= ~COLLIDER_FLAG_PART_UNTOUCHABLE;
    }
}

// Class 0x46's remove-from-parent method: leaves its
// parent and goes back to the world's free queue.
void AddToWorldQueue(Dart* self)
{
    RemoveObjectFromParentList(self);
    AppendToList(&self->world->darts, self);
    SetDartState(self, DART_STATE_FREE);
}

// Class 0x46's copy method: copies the collider from other but keeps this object's own eight bytes
// (ownWords).
void CopyDart(Dart* self, Collider* other)
{
    PooledKeptPair kept = self->ownWords;
    CopyCollider(self, other);
    self->ownWords = kept;
}

// Class 0x46's load method: loads the collider, then
// finds or builds the group it reports landings to.
void LoadDart(Dart* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    FindOrBuildMemberGroup((void**)&self->memberGroup, self);
}

// Class 0x46's notification handler: when its landing clip's player ends, the object has settled.
void HandleDartNotification(Dart* self, s32 kind, void* msg)
{
    HandlePlacedObjectNotification(self, kind, msg);
    if (kind == OBJECT_NOTIFY_ANIMATION_STOPPED) {
        if (msg == self->landingPlayer) {
            self->landingPlayer = NULL;
            SetDartState(self, DART_STATE_LANDED);
        }
    }
}

// Class 0x46's start method: starts the placed object and resolves its links (g_dartLinks).
void StartDart(Dart* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 1, g_dartLinks);
}

// Class 0x46's update method, every frame: a thrown object flies on; a landed one starts fading
// once its delay is over, unless Sly is carrying the barrel it rests on.
void UpdateDart(Dart* self, f32 dt)
{
    UpdateCollider(self, dt);
    switch (self->state) {
    case DART_STATE_FREE:
    case DART_STATE_HELD:
    case DART_STATE_SETTLING:
    case DART_STATE_FADING:
        break;
    case DART_STATE_THROWN:
        UpdateThrownDart(self, dt);
        break;
    case DART_STATE_LANDED:
        if (self->delay < g_gameClock.time - self->stateTime) {
            if (g_player == NULL || self->parent != g_player->heldObject)
                SetDartState(self, DART_STATE_FADING);
        }
        break;
    }
}

// Moves the object to a new state and stamps its time; leaving the flight forgets its target and
// its taker, and entering DART_STATE_FADING starts the fade-out.
void SetDartState(Dart* self, s32 state)
{
    if (self->state != state) {
        if (self->state == DART_STATE_THROWN) {
            self->flightTarget = NULL;
            self->flightTime = 0.0f;
            self->aimHeight = 0.0f;
            self->taker = NULL;
        }
        self->state = state;
        self->stateTime = g_gameClock.time;
        if (state == DART_STATE_FADING) {
            FadeOutPlacedObject(self, self->fadeOutTime);
        }
    }
}

// The hit callback of a thrown object that strikes Sly (UpdateThrownDart): knocks the
// struck object away along the thrown object's horizontal heading (its velocity with z cleared,
// unit length, or +X when it has none) at g_launchHorizontalSpeed, lifted by g_launchLiftSpeed;
// Sly is knocked back.
void LaunchObjectFromDart(PlacedObject* self, PlacedObject* other)
{
    Vec4 away = self->velocity;
    away.z = 0.0f;
    Vec4 push;
    Vec4* awayPtr = &away;
    *(Vu0::Vec*)awayPtr = Vu0::NormalizeOr(Vu0::Vec::Of(away), Vu0::Vec::Of(g_unitXVector));
    const PlacedObjectDescriptor* desc = other->desc02();
    Vu0::Q(push) = Vu0::MulXSum(Vu0::Q(away), Vu0::ScalarAtValue(g_launchHorizontalSpeed), Vu0::Q(g_unitZVector), Vu0::ScalarAtValue(g_launchLiftSpeed));
    desc->setVelocity(other, &push);
    if (IsObjectOfKind(other, CLASS_PLAYER) != 0) {
        SetPlayerState((Player*)other, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
    }
}

// A dart's sounds, heard from 3000 units and at full volume within 300.
static inline void StartDartSound(s32 sound)
{
    StartSoundEffect(sound, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
}

// UpdateDart's step while the object flies at its target. On contact: Sly (unless in a
// barrel) takes a knockback hit; a barrel catches it and it comes to rest there; a resting
// dart is knocked away while this one flies on; anything else is told it was struck.
// Unless caught or flying on, it lands: a sound, a landing event, and back to the free queue.
// With no contact it steers at the point above its target, leading the target's motion.
void UpdateThrownDart(Dart* self, f32 dt)
{
    typedef Vu0::Vec Vec;
    Collider* touched = (Collider*)FindContactingPart(self);
    if (touched != NULL) {
        s32 lands = 1;
        if (touched == (Collider*)g_player && (g_player->state != PLAYER_STATE_CONTEXT || g_player->contextMode != PLAYER_CONTEXT_MODE_BARREL)) {
            HitRequest request;
            InitHitRequest(&request, HIT_KIND_KNOCKBACK, self);
            request.callback = (void (*)())LaunchObjectFromDart;
            g_player->desc05()->applyHit(g_player, &request);
        } else if (IsObjectOfKind(touched, CLASS_BARREL)) {
            // Caught: a sound (and a rumble when Sly carries the barrel), room made by fading
            // the earliest object it holds, then this one rests on it, playing its landing clip.
            StartDartSound(DART_SOUND_CAUGHT);
            if (g_player != NULL && g_player->heldObject == touched) {
                StartPadRecordPattern(&g_padRecord, DART_RUMBLE_CAUGHT, 0.25f);
            }
            if (!(CountDartsInBarrel(touched) < ((Barrel*)touched)->heldLimit)) {
                Dart* earliest = FindEarliestDartInBarrel((Dart*)touched);
                if (earliest != NULL) {
                    SetDartState(earliest, DART_STATE_FADING);
                }
            }
            self->desc->reparent(self, touched);
            self->desc02()->setVelocity(self, &g_zeroVector);
            self->desc02()->setSpin(self, &g_zeroVector);
            SetColliderAnchors(self, 3, NULL, 3, NULL);
            SetDartState(self, DART_STATE_LANDED);
            if (self->landingClip != NULL) {
                CreateAnimationPlayerWithoutPresetTargets(self->landingClip, self, 0.0f, 1.0f, 0, &self->landingPlayer);
                if (self->landingPlayer != NULL) {
                    SetDartState(self, DART_STATE_SETTLING);
                }
            }
            lands = 0;
        } else if (IsObjectOfKind(touched, CLASS_DART)) {
            // A dart resting on a barrel is knocked back to the free queue and this
            // one flies on; one still free, held or in flight stops this one.
            switch (((Dart*)touched)->state) {
            case DART_STATE_FREE:
            case DART_STATE_HELD:
            case DART_STATE_THROWN:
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
            ObjectEvent ev;
            ev.Clear();
            ev.target = touched;
            ev.pos = self->worldPos;
            ev.velocity = self->velocity;
            ev.source = self;
            DeliverObjectEvent(&ev, 0, NULL);
        }
        if (lands) {
            // Tell the member group where it landed (or the world's listener), then back to the
            // free queue.
            StartDartSound(DART_SOUND_LAND);
            BaseObject* group = (BaseObject*)self->memberGroup;
            if (group != NULL) {
                SlotMessage ev;
                ev.flags = DART_LAND_EVENT_KIND;
                ev.vb = self->worldPos;
                group->desc->receiveMessage(group, &ev);
            } else {
                SendPointEventToWorldListener((Quad16*)&self->worldPos, self->landEventValue);
            }
            self->desc->reparent(self, NULL);
            self->desc->removeFromParent(self);
        }
        return;
    }
    // Frozen while Sly is hurt.
    if (g_player != NULL && g_player->state == PLAYER_STATE_HURT) {
        return;
    }
    // Aim where the target will be after the time it takes to get there (at most
    // DART_MAX_LEAD_TIME), aimHeight above it, and fly at that point at flightSpeed, facing it.
    Vec4 aimPoint;
    Vec4 velocity;
    Mat3 facing;
    aimPoint = self->flightTarget->worldPos;
    aimPoint.z = aimPoint.z + self->aimHeight;
    f32 leadTime = Vu0::Distance(aimPoint, self->worldPos) / self->flightSpeed;
    f32 maxLeadTime = DART_MAX_LEAD_TIME;
    if (leadTime < 0.0f) {
        leadTime = 0.0f;
    } else if (maxLeadTime < leadTime) {
        leadTime = maxLeadTime;
    }
    ComputeObjectFrameAtTime(self->flightTarget, NULL, leadTime, &aimPoint, NULL, NULL, NULL);
    aimPoint.z += self->aimHeight;
    u128 speed = Vu0::ScalarAt(self->flightSpeed);
    Vu0::Set(velocity, Vu0::MulX(Vu0::NormalizeOr(Vu0::Sub(Vec::Of(aimPoint), Vec::Of(self->worldPos)), Vec::Of(g_zeroVector)).q, speed));
    self->desc02()->setVelocity(self, &velocity);
    BuildBasisFromX(&velocity, &facing);
    self->desc02()->setRotation(self, &facing);
}

// Class 0x23's init method: sets up the collider with no template object yet.
void InitDartShooter(DartShooter* self)
{
    InitPlayerFlaggedCollider(self);
    self->templateId = -1;
}

// Class 0x23's notification handler: when its state walker arrives at SHOOTER_KEY_IDLE, a holder
// put on hold (SetObjectHold) drops the walker; otherwise the aim part stops aiming and goes back
// to its initial pose, with its mount.
void HandleDartShooterNotification(DartShooter* self, s32 kind, void* msg)
{
    s32 arrivedKey;

    HandlePlacedObjectNotification(self, kind, msg);
    if (kind == OBJECT_NOTIFY_WALKER_EDGE_STARTED) {
        if (msg == self->walker) {
            GetStateWalkerTargetKey((StateWalker*)msg, &arrivedKey);
            if (arrivedKey == SHOOTER_KEY_IDLE) {
                if (self->hold != 0) {
                    DestroyStateWalker(self->walker);
                    self->walker = NULL;
                } else {
                    self->aimPart->aimAttachment->hold = 1;
                    self->aimPart->aimAttachment->hasTarget = 0;
                    self->aimPart->desc02()->setPosition(self->aimPart, &self->aimPart->initialPos);
                    self->aimPart->desc02()->setRotation(self->aimPart, &self->aimPart->initialRot);
                    self->aimPartMount->desc02()->setRotation(self->aimPartMount, &self->aimPartMount->initialRot);
                }
            }
        }
    }
}

// After loading: looks up each stored item id and keeps the rats (class 0x41) found.
void PostLoadDartShooter(DartShooter* self)
{
    PostLoadPlacedObject(self);
    for (s32 i = 0; i < self->itemIdCount; i++) {
        BaseObject* item = FindNearestObjectById(self->world, self->itemIds[i], self);
        if (item != NULL && IsObjectOfKind(item, CLASS_RAT) != 0) {
            self->items[self->itemCount++] = (Rat*)item;
        }
    }
}

// Queued by StartDartShooter to run once the world is up: Sly's rig becomes the throw target.
void SyncDartShooterWithPlayer(DartShooter* self)
{
    if (g_player != NULL) {
        self->throwTarget = g_player->rigObject;
    }
}

// Class 0x23's start method: fills the world's free queue with the holder's darts: the
// template object (templateId) gives the pose they are taken at and their parent, and is copied
// until there are objectCount objects in all, each started and sent to the queue, the template
// last. Then waits for Sly (SyncDartShooterWithPlayer)
// and starts the state walker at SHOOTER_KEY_IDLE.
void StartDartShooter(DartShooter* self)
{
    StartMaskedCollider(self);
    ResolveObjectLinks(self, 3, g_takerLinks);
    self->aimPart->aimAttachment->hold = 1;
    PlacedObject* original = (PlacedObject*)FindDescendantById(self->world, self->templateId, self);
    self->savedPos = original->initialPos;
    self->savedRot = original->initialRot;
    self->savedParent = original->parent;
    for (s32 made = 1; made < self->objectCount; made++) {
        BaseObject* copy = (BaseObject*)CreateObjectCopy(original, original->world, NULL);
        if (copy->desc->postLoad != NULL) {
            copy->desc->postLoad(copy);
        }
        copy->desc->start(copy);
        copy->desc->removeFromParent(copy);
    }
    original->desc->reparent(original, NULL);
    original->desc->removeFromParent(original);
    AppendQueuedCall(self->world, (void*)SyncDartShooterWithPlayer, self, 0, 0);
    self->walker = CreateStateWalker(self->stateGraph, self, SHOOTER_KEY_IDLE, 1);
}

// Class 0x23's update method, every frame: while it is not on hold and knows Sly, and its walker
// rests at a key, picks the next key: Sly near beats items in range, which beat idling; while
// aiming it takes an object and throws it (the throw keys go back to the aim they came from).
void UpdateDartShooter(DartShooter* self, f32 dt)
{
    s32 keys[2]; // the walker's current key, then the one to go to
    UpdateMaskedCollider(self, dt);
    if (self->hold == 0 && self->throwTarget != NULL && self->walker != NULL) {
        GetStateWalkerCurrentKey(self->walker, &keys[0]);
        GetStateWalkerTargetKey(self->walker, &keys[1]);
        if (keys[1] == -1) keys[1] = keys[0];
        if (keys[0] == keys[1]) {
            switch (keys[0]) {
            case SHOOTER_KEY_IDLE:
                if (self->playerTouched != 0) keys[1] = SHOOTER_KEY_AIM_AT_SLY;
                else if (self->collectedCount > 0) keys[1] = SHOOTER_KEY_AIM_AT_RAT;
                break;
            case SHOOTER_KEY_AIM_AT_SLY:
                if (self->playerTouched == 0) {
                    if (self->collectedCount > 0) keys[1] = SHOOTER_KEY_AIM_AT_RAT;
                    else keys[1] = SHOOTER_KEY_IDLE;
                } else {
                    UpdateDartShooterAim(self, &keys[1]);
                }
                break;
            case SHOOTER_KEY_AIM_AT_RAT:
                if (self->playerTouched != 0) keys[1] = SHOOTER_KEY_AIM_AT_SLY;
                else if (self->collectedCount <= 0) keys[1] = SHOOTER_KEY_IDLE;
                else UpdateDartShooterAim(self, &keys[1]);
                break;
            case SHOOTER_KEY_THROW_AT_SLY:
                ThrowHeldDart(self);
                keys[1] = SHOOTER_KEY_AIM_AT_SLY;
                break;
            case SHOOTER_KEY_THROW_AT_RAT:
                ThrowHeldDart(self);
                keys[1] = SHOOTER_KEY_AIM_AT_RAT;
                break;
            }
            if (keys[1] != keys[0]) SetDartShooterWalkerState(self, keys[1]);
        }
    }
}

// The contact filter: the holder ignores a dart
// it took; anything else the colliders' test decides.
s32 TestDartShooterIgnoresContact(DartShooter* self, Collider* other)
{
    if (IsObjectOfKind(other, CLASS_DART) != 0) {
        if (((Dart*)other)->taker == self) {
            return 1;
        }
    }
    return TestCollidersIgnoreContact(self, other);
}

// Class 0x23's activation handler: sends the object it holds back to the free queue, snaps
// the walker to SHOOTER_KEY_IDLE and drops it once there, and tells the aim attachment (its release
// method, with 7) before the masked collider's own activation.
void ReleaseDartShooter(DartShooter* self)
{
    s32 currentKey;

    if (self->heldObject != NULL) {
        self->heldObject->desc->reparent(self->heldObject, NULL);
        self->heldObject->desc->removeFromParent(self->heldObject);
    }
    if (self->walker != NULL) {
        TeleportStateWalker(self->walker, SHOOTER_KEY_IDLE);
        GetStateWalkerCurrentKey(self->walker, &currentKey);
        if (currentKey == SHOOTER_KEY_IDLE) {
            DestroyStateWalker(self->walker);
            self->walker = NULL;
        }
    }
    AimAttachment* aim = self->aimPart->aimAttachment;
    aim->vt->release(aim, 7);
    HandleMaskedColliderActivation(self);
}

// Sends the holder's state walker toward key unless it is there or already heading there.
// Leaving SHOOTER_KEY_IDLE frees the aim part; the aim keys pick what it aims at and, unless
// coming back from a throw, let it take an object at once.
void SetDartShooterWalkerState(DartShooter* self, s32 key)
{
    s32 current;

    GetStateWalkerTargetKey(self->walker, &current);
    if (current == -1) {
        GetStateWalkerCurrentKey(self->walker, &current);
    }
    if (key == current) {
        return;
    }
    if (current == SHOOTER_KEY_IDLE) {
        self->aimPart->aimAttachment->hold = 0;
    }
    if (key < SHOOTER_KEY_THROW_AT_SLY) {
        if (key >= SHOOTER_KEY_AIM_AT_SLY) {
            self->aimPart->aimAttachment->hasTarget = (key == SHOOTER_KEY_AIM_AT_RAT);
            // Not when coming back from a throw (SHOOTER_KEY_THROW_AT_SLY or SHOOTER_KEY_THROW_AT_RAT).
            if (current != SHOOTER_KEY_THROW_AT_SLY && current != SHOOTER_KEY_THROW_AT_RAT) {
                self->acquireTime = 0;
            }
        }
    }
    SetStateWalkerTarget(self->walker, key);
}

// UpdateDartShooter's step while aiming (*key is the key to go to). At Sly it aims through the
// throw target; at an item it keeps aiming at an item in range that is still there. Once
// acquireDelay has passed since it last took an object, it takes one and goes to the throw key.
void UpdateDartShooterAim(DartShooter* self, s32* key)
{
    if (*key == SHOOTER_KEY_AIM_AT_SLY) {
        self->aimPart->aimAttachment->hasTarget = 0;
        if (self->acquireDelay < g_gameClock.time - self->acquireTime) {
            if (AcquireDart(self)) {
                *key = SHOOTER_KEY_THROW_AT_SLY;
            }
        }
        return;
    }
    if (self->targetObject == NULL || IsObjectAttached(self->targetObject) == 0
        || self->targetObject->state == RAT_STATE_CAUGHT || self->targetObject->state == RAT_STATE_HIDDEN) {
        self->targetObject = FindFirstAttachedRat(self);
    }
    if (self->targetObject == NULL) {
        return;
    }
    AssignAimTarget((AimAttachment*)self->aimPart->aimAttachment, self->targetObject, &g_zeroVector);
    if (self->acquireDelay < g_gameClock.time - self->acquireTime) {
        if (AcquireDart(self)) {
            *key = SHOOTER_KEY_THROW_AT_RAT;
        }
    }
}

// Gives the holder an object to throw: the first in the world's free queue, put under the
// template's parent at the saved pose, still, in DART_STATE_HELD. With the queue empty (or an
// object still fading for it) it has the earliest resting object fade to free one. Returns 1
// when the holder has an object.
s32 AcquireDart(DartShooter* self)
{
    Dart* object;

    if (self->heldObject != NULL) {
        return 1;
    }
    if (self->reservedObject != NULL) {
        if (self->reservedObject->state != DART_STATE_FADING) {
            self->reservedObject = NULL;
        }
    }
    if (IsListEmpty(&self->world->darts) != 0 || self->reservedObject != NULL) {
        SelectEarliestDart(self);
        return 0;
    }
    object = (Dart*)self->world->darts.head;
    object->taker = self;
    object->desc->addToParent(object);
    object->desc->reparent(object, self->savedParent);
    SetColliderAnchors(object, 3, NULL, 3, NULL);
    object->desc03()->setPosition(object, &self->savedPos);
    object->desc03()->setRotation(object, &self->savedRot);
    object->desc03()->setVelocity(object, &g_zeroVector);
    object->desc03()->setSpin(object, &g_zeroVector);
    SetDartState(object, DART_STATE_HELD);
    self->heldObject = object;
    self->acquireTime = g_gameClock.time;
    return 1;
}

// Throws the held object: at the aimed item (SHOOTER_RAT_THROW_HEIGHT above it) when aiming at
// one that is still there (none left: no throw), else at Sly (throwHeight above him). The object
// faces the aim point and flies at its flightSpeed toward where the target will be when it gets
// there; the world listener and the holder's script (event 0xD, with the object) hear of it.
void ThrowHeldDart(DartShooter* self)
{
    Vec4 aimPoint;
    Vec4 toAim;
    Vec4 targetVelocity;
    Vec4 lead;
    Vec4 velocity;
    Mat3 facing;
    Dart* thrown;
    void* args[1];
    PlacedObject* target;
    f32 height;
    if (self->targetObject != NULL && self->aimPart->aimAttachment->hasTarget != 0) {
        if (IsObjectAttached(self->targetObject) == 0 || self->targetObject->state == RAT_STATE_CAUGHT || self->targetObject->state == RAT_STATE_HIDDEN) {
            self->targetObject = NULL;
            return;
        }
        height = SHOOTER_RAT_THROW_HEIGHT;
        target = self->targetObject;
    } else {
        target = self->throwTarget;
        height = self->throwHeight;
    }
    thrown = (Dart*)self->heldObject;
    self->targetObject = NULL;
    self->heldObject = NULL;
    thrown->desc->reparent(thrown, NULL);
    SetColliderAnchors(thrown, 0, NULL, 0, NULL);
    if (thrown->baseAttachment != NULL) {
        Attachment* attachment = thrown->baseAttachment;
        attachment->vt->release(attachment, 7);
    }
    // Face the point above the target; the flight time at flightSpeed gives how far the target
    // moves meanwhile, and the object flies at that led point.
    aimPoint = target->worldPos;
    aimPoint.z += height;
    Vu0::Q(toAim) = Vu0::Sub(Vu0::Q(aimPoint), Vu0::Q(thrown->worldPos));
    BuildBasisFromX(&toAim, &facing);
    thrown->desc02()->setRotation(thrown, &facing);
    thrown->flightTime = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(toAim))) / thrown->flightSpeed;
    TransformDirectionBetweenFrames(target->root, NULL, &target->root->velocity, &targetVelocity);
    Vu0::Q(lead) = Vu0::MulX(Vu0::Q(targetVelocity), Vu0::ScalarAt(thrown->flightTime));
    Vu0::Q(aimPoint) = Vu0::Add(Vu0::Q(aimPoint), Vu0::Q(lead));
    Vu0::Q(toAim) = Vu0::Sub(Vu0::Q(aimPoint), Vu0::Q(thrown->worldPos));
    thrown->flightTime = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(toAim))) / thrown->flightSpeed;
    Vu0::Q(toAim) = Vu0::DivX(Vu0::Q(toAim), Vu0::Length(Vu0::Q(toAim)));
    Vu0::Q(velocity) = Vu0::MulX(Vu0::Q(toAim), Vu0::ScalarAt(thrown->flightSpeed));
    thrown->desc02()->setVelocity(thrown, &velocity);
    SetDartState(thrown, DART_STATE_THROWN);
    thrown->flightTarget = (Collider*)target;
    thrown->aimHeight = height;
    SendPointEventToWorldListener((Quad16*)&thrown->worldPos, thrown->throwEventValue);
    args[0] = &thrown;
    TriggerScriptEvent(self, SCRIPT_EVENT_LAUNCHED, 1, args);
}

// Frees a dart for the shooter (AcquireDart), unless one is fading for it already: of the darts
// stuck in the barrels on g_barrelList, the one that stuck first starts fading and is kept as
// reservedObject.
void SelectEarliestDart(DartShooter* self)
{
    ListFrame frame;
    if (self->reservedObject != NULL) return;
    Barrel* barrel = (Barrel*)g_barrelList.head;
    Dart* earliest = NULL;
    f32 earliestTime = F32_MAX;
    while (barrel != NULL) {
        Dart* candidate = FindEarliestDartInBarrel(barrel);
        barrel = (Barrel*)barrel->listLink.next;

        if (candidate != NULL && candidate->stateTime < earliestTime) { earliest = candidate; earliestTime = candidate->stateTime; }
    }
    if (earliest != NULL) { SetDartState(earliest, DART_STATE_FADING); self->reservedObject = earliest; }
}

// The first rat in range that is still in the world, neither caught nor hidden in its hole, or null.
Rat* FindFirstAttachedRat(DartShooter* self)
{
    for (s32 i = 0; i < self->collectedCount; ++i) {
        Rat* candidate = self->collected[i];
        if (IsObjectAttached(candidate) == 0) continue;
        if (candidate->state == RAT_STATE_CAUGHT) continue;
        if (candidate->state == RAT_STATE_HIDDEN) continue;
        return candidate;
    }
    return NULL;
}

// Adds an item's object id to the holder's list (PostLoadDartShooter looks them up).
void AddDartShooterItem(DartShooter* self, s32 itemId)
{
    u32 count = (u32)self->itemIdCount;
    if (count < SHOOTER_MAX_ITEMS) {
        self->itemIds[count] = itemId;
        self->itemIdCount = count + 1;
    }
}

// Forgets what is in range: the items and Sly.
void ResetCollectedItems(DartShooter* self)
{
    self->collectedCount = 0;
    self->playerTouched = 0;
}

// Notes an object in the holder's range: Sly, or one of its own listed items.
void RecordCollectedItem(DartShooter* self, void* object)
{
    if (IsObjectOfKind((BaseObject*)object, CLASS_PLAYER)) {
        self->playerTouched = 1;
        return;
    }
    if (!IsObjectOfKind((BaseObject*)object, CLASS_RAT)) {
        return;
    }
    s32 found = 0;
    for (s32 i = 0; i < self->itemCount; i++) {
        if (self->items[i] == object) {
            found = 1;
            break;
        }
    }
    if (found) {
        u32 count = self->collectedCount;
        if (count < SHOOTER_MAX_ITEMS) {
            self->collected[count] = (Rat*)object;
            self->collectedCount = count + 1;
        }
    }
}

// The file's globals: those its functions read.
ObjectLink g_dartLinks[1] = { { 2, 0x2BC, offsetof(Dart, landingClip) } };
f32 g_launchHorizontalSpeed = 500.0f;
f32 g_launchLiftSpeed = 800.0f;
ObjectLink g_takerLinks[3] = { { 4, 0x2B4, offsetof(DartShooter, aimPart) }, { 4, 0x2B5, offsetof(DartShooter, aimPartMount) }, { 0, 0x2B6, offsetof(DartShooter, stateGraph) } };
