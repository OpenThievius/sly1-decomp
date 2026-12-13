// SPDX-License-Identifier: CC0-1.0
// 0x14EE40 to 0x1504E0: the pooled objects (class 0x46, the objects a holder's pool throws) and
// their holder (class 0x23), which aims and throws them and records the items it collects. Its
// .rodata (0x249FE0 to 0x24A018) is the jump tables of UpdatePooledObject and UpdatePooledHolder
// and SelectEarliestPooledObject's FLT_MAX; its .data (0x261CC8 to 0x261D04) is their link tables
// and launch speeds.
// The range from here to 0x1533A8 was one file until 2026-12-10 and is now six, cut by role:
// pooled_object.cpp, step_sequence.cpp, assist_controller.cpp, object_list.cpp, packet_writer.cpp
// and texture_render_object.cpp. Evidence: the range's end (active_set_solver.cpp says why its
// .rodata and .data start a file); its start, after path_curve.cpp, is unchanged.
// Choice: no signal shows a boundary inside the range: no static initializer, and no gap in its
// .rodata or .data that one file would not leave too (each is a jump table's 16 or an aggregate's
// 8). Within the range each part's .rodata and .data are read only by its own functions, so each
// cut lies where the data separates with no global crossing it. This file's end could be any
// function start from 0x150338 (after SelectEarliestPooledObject, the reader of its FLT_MAX) to
// 0x150570 (ReadSequenceSteps, the first reader of step_sequence.cpp's .rodata); it is at
// 0x1504E0, the first step sequence method.
// Its name is ours, after its first class.
#include "listed_collision_part.h"
#include "common.h"
#include "game_clock.h"
#include "hit_kind.h"
#include "player_state.h"
#include "pooled_object.h"
#include "object_event.h"
#include "masked_collider.h"
#include "object_link.h"
#include "list_iter.h"
#include "attachment.h"
#include "globals.h"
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
#include "functions/zone_collider.h"
#include "functions/target_lists.h"
#include "functions/world.h"
#include "math_constants.h"
#include "object_message.h"

// The keys of a pooled holder's state walker (PooledHolder::walker).
enum {
    HOLDER_KEY_IDLE = 0x2B7,            // nothing to aim at; the aim part rests at its initial pose
    HOLDER_KEY_AIM_AT_SLY = 0x2B8,      // Sly is near: aims at him
    HOLDER_KEY_AIM_AT_ITEM = 0x2B9,     // aims at a collected item
    HOLDER_KEY_THROW_AT_SLY = 0x2BA,    // throws, then back to HOLDER_KEY_AIM_AT_SLY
    HOLDER_KEY_THROW_AT_ITEM = 0x2BB,   // throws, then back to HOLDER_KEY_AIM_AT_ITEM
};

#define POOLED_SOUND_LAND 0x33      // a thrown object lands
#define POOLED_SOUND_CAUGHT 0x34    // a catcher catches one
#define POOLED_RUMBLE_CAUGHT 4      // the pad pattern when the catcher Sly holds catches one
#define POOLED_LAND_EVENT_KIND 4    // the flags of the landing message: its point (SlotMessage::vb)
#define POOLED_MAX_LEAD_TIME 0.25f  // a thrown object aims at most this far ahead of its target
#define HOLDER_AIMED_THROW_HEIGHT 15.0f // the height above an aimed item a throw goes to
#define HOLDER_MAX_ITEMS 8              // itemIds, items and collected hold at most this many

// This file's data, defined at its end.
extern ObjectLink g_pooledObjectLinks[1];
extern ObjectLink g_takerLinks[3];
extern f32 g_launchHorizontalSpeed;
extern f32 g_launchLiftSpeed;

// This file's functions, called before their definitions.
void UpdateThrownPooledObject(PooledObject* self, f32 dt);
void SetPooledHolderWalkerState(PooledHolder* self, s32 code);
void UpdatePooledHolderAim(PooledHolder* self, s32* state);
s32 AcquirePooledObject(PooledHolder* self);
void ThrowHeldPooledObject(PooledHolder* self);
void SelectEarliestPooledObject(PooledHolder* self);
PooledObject* FindFirstAttachedPooledObject(PooledHolder* self);

// Class 0x46's init method: sets up the collider with no state yet.
void InitPooledObject(PooledObject* self)
{
    InitCollider(self);
    SetPooledObjectState(self, POOLED_STATE_NONE);
}

// Class 0x46's register method: takes the object out of the world's free queue as it enters a
// parent, registers it as a collider and marks whether it rests on a catcher.
void RemoveFromWorldQueue(PooledObject* self)
{
    RegisterCollider(self);
    if (IsInList(&self->world->pooledObjects, self)) RemoveFromList(&self->world->pooledObjects, self);
    if (self->parent != NULL && IsObjectOfKind(self->parent, CLASS_LISTED_COLLISION_PART) != 0) {
        self->colliderFlags |= COLLIDER_FLAG_PART_UNTOUCHABLE;
    } else {
        self->colliderFlags &= ~COLLIDER_FLAG_PART_UNTOUCHABLE;
    }
}

// Class 0x46's remove-from-parent method: leaves its
// parent and goes back to the world's free queue.
void AddToWorldQueue(PooledObject* self)
{
    RemoveObjectFromParentList(self);
    AppendToList(&self->world->pooledObjects, self);
    SetPooledObjectState(self, POOLED_STATE_FREE);
}

// Class 0x46's copy method: copies the collider from other but keeps this object's own eight bytes
// (ownWords).
void CopyPooledObject(PooledObject* self, Collider* other)
{
    PooledKeptPair kept = self->ownWords;
    CopyCollider(self, other);
    self->ownWords = kept;
}

// Class 0x46's load method: loads the collider, then
// finds or builds the group it reports landings to.
void LoadPooledObject(PooledObject* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    FindOrBuildMemberGroup((void**)&self->memberGroup, self);
}

// Class 0x46's notification handler: when its landing clip's player ends, the object has settled.
void HandlePooledObjectNotification(PooledObject* self, s32 kind, void* msg)
{
    HandlePlacedObjectNotification(self, kind, msg);
    if (kind == OBJECT_NOTIFY_ANIMATION_STOPPED) {
        if (msg == self->landingPlayer) {
            self->landingPlayer = NULL;
            SetPooledObjectState(self, POOLED_STATE_LANDED);
        }
    }
}

// Class 0x46's start method: starts the placed object and resolves its links (g_pooledObjectLinks).
void StartPooledObject(PooledObject* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 1, g_pooledObjectLinks);
}

// Class 0x46's update method, every frame: a thrown object flies on; a landed one starts fading
// once its delay is over, unless Sly is carrying the catcher it rests on.
void UpdatePooledObject(PooledObject* self, f32 dt)
{
    UpdateCollider(self, dt);
    switch (self->state) {
    case POOLED_STATE_FREE:
    case POOLED_STATE_HELD:
    case POOLED_STATE_SETTLING:
    case POOLED_STATE_FADING:
        break;
    case POOLED_STATE_THROWN:
        UpdateThrownPooledObject(self, dt);
        break;
    case POOLED_STATE_LANDED:
        if (self->delay < g_gameClock.time - self->stateTime) {
            if (g_player == NULL || self->parent != g_player->heldObject)
                SetPooledObjectState(self, POOLED_STATE_FADING);
        }
        break;
    }
}

// Moves the object to a new state and stamps its time; leaving the flight forgets its target and
// its taker, and entering POOLED_STATE_FADING starts the fade-out.
void SetPooledObjectState(PooledObject* self, s32 state)
{
    if (self->state != state) {
        if (self->state == POOLED_STATE_THROWN) {
            self->flightTarget = NULL;
            self->flightTime = 0.0f;
            self->aimHeight = 0.0f;
            self->taker = NULL;
        }
        self->state = state;
        self->stateTime = g_gameClock.time;
        if (state == POOLED_STATE_FADING) {
            FadeOutPlacedObject(self, self->fadeOutTime);
        }
    }
}

// The hit callback of a thrown object that strikes Sly (UpdateThrownPooledObject): knocks the
// struck object away along the thrown object's horizontal heading (its velocity with z cleared,
// unit length, or +X when it has none) at g_launchHorizontalSpeed, lifted by g_launchLiftSpeed;
// Sly is knocked back.
void LaunchObjectFromPooledObject(PlacedObject* self, PlacedObject* other)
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

// A pooled object's sounds, heard from 3000 units and at full volume within 300.
static inline void StartPooledObjectSound(s32 sound)
{
    StartSoundEffect(sound, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
}

// UpdatePooledObject's step while the object flies at its target. On contact: Sly (unless in a
// barrel) takes a knockback hit; a catcher catches it and it comes to rest there; a resting
// pooled object is knocked away while this one flies on; anything else is told it was struck.
// Unless caught or flying on, it lands: a sound, a landing event, and back to the free queue.
// With no contact it steers at the point above its target, leading the target's motion.
void UpdateThrownPooledObject(PooledObject* self, f32 dt)
{
    typedef Vu0::Vec Vec;
    Collider* touched = (Collider*)FindContactingPart(self);
    if (touched != NULL) {
        s32 lands = 1;
        if (touched == (Collider*)g_player && (g_player->state != PLAYER_STATE_CONTEXT || g_player->contextMode != PLAYER_CONTEXT_MODE_BARREL)) {
            HitRequest request;
            InitHitRequest(&request, HIT_KIND_KNOCKBACK, self);
            request.callback = (void (*)())LaunchObjectFromPooledObject;
            g_player->desc05()->applyHit(g_player, &request);
        } else if (IsObjectOfKind(touched, CLASS_LISTED_COLLISION_PART)) {
            // Caught: a sound (and a rumble when Sly carries the catcher), room made by fading
            // the earliest object it holds, then this one rests on it, playing its landing clip.
            StartPooledObjectSound(POOLED_SOUND_CAUGHT);
            if (g_player != NULL && g_player->heldObject == touched) {
                StartPadRecordPattern(&g_padRecord, POOLED_RUMBLE_CAUGHT, 0.25f);
            }
            if (!(CountHeldPooledChildren(touched) < ((ListedCollisionPart*)touched)->heldLimit)) {
                PooledObject* earliest = FindEarliestPooledChild((PooledObject*)touched);
                if (earliest != NULL) {
                    SetPooledObjectState(earliest, POOLED_STATE_FADING);
                }
            }
            self->desc->reparent(self, touched);
            self->desc02()->setVelocity(self, &g_zeroVector);
            self->desc02()->setSpin(self, &g_zeroVector);
            SetColliderAnchors(self, 3, NULL, 3, NULL);
            SetPooledObjectState(self, POOLED_STATE_LANDED);
            if (self->landingClip != NULL) {
                CreateAnimationPlayerWithoutPresetTargets(self->landingClip, self, 0.0f, 1.0f, 0, &self->landingPlayer);
                if (self->landingPlayer != NULL) {
                    SetPooledObjectState(self, POOLED_STATE_SETTLING);
                }
            }
            lands = 0;
        } else if (IsObjectOfKind(touched, CLASS_POOLED_OBJECT)) {
            // A pooled object resting on a catcher is knocked back to the free queue and this
            // one flies on; one still free, held or in flight stops this one.
            switch (((PooledObject*)touched)->state) {
            case POOLED_STATE_FREE:
            case POOLED_STATE_HELD:
            case POOLED_STATE_THROWN:
                break;
            case POOLED_STATE_SETTLING:
            case POOLED_STATE_LANDED:
            case POOLED_STATE_FADING:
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
            StartPooledObjectSound(POOLED_SOUND_LAND);
            BaseObject* group = (BaseObject*)self->memberGroup;
            if (group != NULL) {
                SlotMessage ev;
                ev.flags = POOLED_LAND_EVENT_KIND;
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
    // POOLED_MAX_LEAD_TIME), aimHeight above it, and fly at that point at flightSpeed, facing it.
    Vec4 aimPoint;
    Vec4 velocity;
    Mat3 facing;
    aimPoint = self->flightTarget->worldPos;
    aimPoint.z = aimPoint.z + self->aimHeight;
    f32 leadTime = Vu0::Distance(aimPoint, self->worldPos) / self->flightSpeed;
    f32 maxLeadTime = POOLED_MAX_LEAD_TIME;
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
void InitPooledHolder(PooledHolder* self)
{
    InitPlayerFlaggedCollider(self);
    self->templateId = -1;
}

// Class 0x23's notification handler: when its state walker arrives at HOLDER_KEY_IDLE, a holder
// put on hold (SetObjectHold) drops the walker; otherwise the aim part stops aiming and goes back
// to its initial pose, with its mount.
void HandlePooledHolderNotification(PooledHolder* self, s32 kind, void* msg)
{
    s32 arrivedKey;

    HandlePlacedObjectNotification(self, kind, msg);
    if (kind == OBJECT_NOTIFY_WALKER_EDGE_STARTED) {
        if (msg == self->walker) {
            GetStateWalkerTargetKey((StateWalker*)msg, &arrivedKey);
            if (arrivedKey == HOLDER_KEY_IDLE) {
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
void PostLoadPooledHolder(PooledHolder* self)
{
    PostLoadPlacedObject(self);
    for (s32 i = 0; i < self->itemIdCount; i++) {
        BaseObject* item = FindNearestObjectById(self->world, self->itemIds[i], self);
        if (item != NULL && IsObjectOfKind(item, CLASS_RAT) != 0) {
            self->items[self->itemCount++] = (Rat*)item;
        }
    }
}

// Queued by StartPooledHolder to run once the world is up: Sly's rig becomes the throw target.
void SyncPooledHolderWithPlayer(PooledHolder* self)
{
    if (g_player != NULL) {
        self->throwTarget = g_player->rigObject;
    }
}

// Class 0x23's start method: fills the world's free queue with the holder's pooled objects: the
// template object (templateId) gives the pose they are taken at and their parent, and is copied
// until there are objectCount objects in all, each started and sent to the queue, the template
// last. Then waits for Sly (SyncPooledHolderWithPlayer)
// and starts the state walker at HOLDER_KEY_IDLE.
void StartPooledHolder(PooledHolder* self)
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
    AppendQueuedCall(self->world, (void*)SyncPooledHolderWithPlayer, self, 0, 0);
    self->walker = CreateStateWalker(self->stateGraph, self, HOLDER_KEY_IDLE, 1);
}

// Class 0x23's update method, every frame: while it is not on hold and knows Sly, and its walker
// rests at a key, picks the next key: Sly near beats items in range, which beat idling; while
// aiming it takes an object and throws it (the throw keys go back to the aim they came from).
void UpdatePooledHolder(PooledHolder* self, f32 dt)
{
    s32 keys[2]; // the walker's current key, then the one to go to
    UpdateMaskedCollider(self, dt);
    if (self->hold == 0 && self->throwTarget != NULL && self->walker != NULL) {
        GetStateWalkerCurrentKey(self->walker, &keys[0]);
        GetStateWalkerTargetKey(self->walker, &keys[1]);
        if (keys[1] == -1) keys[1] = keys[0];
        if (keys[0] == keys[1]) {
            switch (keys[0]) {
            case HOLDER_KEY_IDLE:
                if (self->playerTouched != 0) keys[1] = HOLDER_KEY_AIM_AT_SLY;
                else if (self->collectedCount > 0) keys[1] = HOLDER_KEY_AIM_AT_ITEM;
                break;
            case HOLDER_KEY_AIM_AT_SLY:
                if (self->playerTouched == 0) {
                    if (self->collectedCount > 0) keys[1] = HOLDER_KEY_AIM_AT_ITEM;
                    else keys[1] = HOLDER_KEY_IDLE;
                } else {
                    UpdatePooledHolderAim(self, &keys[1]);
                }
                break;
            case HOLDER_KEY_AIM_AT_ITEM:
                if (self->playerTouched != 0) keys[1] = HOLDER_KEY_AIM_AT_SLY;
                else if (self->collectedCount <= 0) keys[1] = HOLDER_KEY_IDLE;
                else UpdatePooledHolderAim(self, &keys[1]);
                break;
            case HOLDER_KEY_THROW_AT_SLY:
                ThrowHeldPooledObject(self);
                keys[1] = HOLDER_KEY_AIM_AT_SLY;
                break;
            case HOLDER_KEY_THROW_AT_ITEM:
                ThrowHeldPooledObject(self);
                keys[1] = HOLDER_KEY_AIM_AT_ITEM;
                break;
            }
            if (keys[1] != keys[0]) SetPooledHolderWalkerState(self, keys[1]);
        }
    }
}

// The contact filter: the holder ignores a pooled object
// it took; anything else the colliders' test decides.
s32 TestPooledHolderIgnoresContact(PooledHolder* self, Collider* other)
{
    if (IsObjectOfKind(other, CLASS_POOLED_OBJECT) != 0) {
        if (((PooledObject*)other)->taker == self) {
            return 1;
        }
    }
    return TestCollidersIgnoreContact(self, other);
}

// Class 0x23's activation handler: sends the object it holds back to the free queue, snaps
// the walker to HOLDER_KEY_IDLE and drops it once there, and tells the aim attachment (its release
// method, with 7) before the masked collider's own activation.
void ReleasePooledHolder(PooledHolder* self)
{
    s32 currentKey;

    if (self->heldObject != NULL) {
        self->heldObject->desc->reparent(self->heldObject, NULL);
        self->heldObject->desc->removeFromParent(self->heldObject);
    }
    if (self->walker != NULL) {
        TeleportStateWalker(self->walker, HOLDER_KEY_IDLE);
        GetStateWalkerCurrentKey(self->walker, &currentKey);
        if (currentKey == HOLDER_KEY_IDLE) {
            DestroyStateWalker(self->walker);
            self->walker = NULL;
        }
    }
    AimAttachment* aim = self->aimPart->aimAttachment;
    aim->vt->release(aim, 7);
    HandleMaskedColliderActivation(self);
}

// Sends the holder's state walker toward key unless it is there or already heading there.
// Leaving HOLDER_KEY_IDLE frees the aim part; the aim keys pick what it aims at and, unless
// coming back from a throw, let it take an object at once.
void SetPooledHolderWalkerState(PooledHolder* self, s32 key)
{
    s32 current;

    GetStateWalkerTargetKey(self->walker, &current);
    if (current == -1) {
        GetStateWalkerCurrentKey(self->walker, &current);
    }
    if (key == current) {
        return;
    }
    if (current == HOLDER_KEY_IDLE) {
        self->aimPart->aimAttachment->hold = 0;
    }
    if (key < HOLDER_KEY_THROW_AT_SLY) {
        if (key >= HOLDER_KEY_AIM_AT_SLY) {
            self->aimPart->aimAttachment->hasTarget = (key == HOLDER_KEY_AIM_AT_ITEM);
            // Not when coming back from a throw (HOLDER_KEY_THROW_AT_SLY or HOLDER_KEY_THROW_AT_ITEM).
            if (current != HOLDER_KEY_THROW_AT_SLY && current != HOLDER_KEY_THROW_AT_ITEM) {
                self->acquireTime = 0;
            }
        }
    }
    SetStateWalkerTarget(self->walker, key);
}

// UpdatePooledHolder's step while aiming (*key is the key to go to). At Sly it aims through the
// throw target; at an item it keeps aiming at an item in range that is still there. Once
// acquireDelay has passed since it last took an object, it takes one and goes to the throw key.
void UpdatePooledHolderAim(PooledHolder* self, s32* key)
{
    if (*key == HOLDER_KEY_AIM_AT_SLY) {
        self->aimPart->aimAttachment->hasTarget = 0;
        if (self->acquireDelay < g_gameClock.time - self->acquireTime) {
            if (AcquirePooledObject(self)) {
                *key = HOLDER_KEY_THROW_AT_SLY;
            }
        }
        return;
    }
    if (self->targetObject == NULL || IsObjectAttached(self->targetObject) == 0
        || self->targetObject->state == POOLED_STATE_SETTLING || self->targetObject->state == POOLED_STATE_LANDED) {
        self->targetObject = FindFirstAttachedPooledObject(self);
    }
    if (self->targetObject == NULL) {
        return;
    }
    AssignAimTarget((AimAttachment*)self->aimPart->aimAttachment, self->targetObject, &g_zeroVector);
    if (self->acquireDelay < g_gameClock.time - self->acquireTime) {
        if (AcquirePooledObject(self)) {
            *key = HOLDER_KEY_THROW_AT_ITEM;
        }
    }
}

// Gives the holder an object to throw: the first in the world's free queue, put under the
// template's parent at the saved pose, still, in POOLED_STATE_HELD. With the queue empty (or an
// object still fading for it) it has the earliest resting object fade to free one. Returns 1
// when the holder has an object.
s32 AcquirePooledObject(PooledHolder* self)
{
    PooledObject* object;

    if (self->heldObject != NULL) {
        return 1;
    }
    if (self->reservedObject != NULL) {
        if (self->reservedObject->state != POOLED_STATE_FADING) {
            self->reservedObject = NULL;
        }
    }
    if (IsListEmpty(&self->world->pooledObjects) != 0 || self->reservedObject != NULL) {
        SelectEarliestPooledObject(self);
        return 0;
    }
    object = (PooledObject*)self->world->pooledObjects.head;
    object->taker = self;
    object->desc->addToParent(object);
    object->desc->reparent(object, self->savedParent);
    SetColliderAnchors(object, 3, NULL, 3, NULL);
    object->desc03()->setPosition(object, &self->savedPos);
    object->desc03()->setRotation(object, &self->savedRot);
    object->desc03()->setVelocity(object, &g_zeroVector);
    object->desc03()->setSpin(object, &g_zeroVector);
    SetPooledObjectState(object, POOLED_STATE_HELD);
    self->heldObject = object;
    self->acquireTime = g_gameClock.time;
    return 1;
}

// Throws the held object: at the aimed item (HOLDER_AIMED_THROW_HEIGHT above it) when aiming at
// one that is still there (none left: no throw), else at Sly (throwHeight above him). The object
// faces the aim point and flies at its flightSpeed toward where the target will be when it gets
// there; the world listener and the holder's script (event 0xD, with the object) hear of it.
void ThrowHeldPooledObject(PooledHolder* self)
{
    Vec4 aimPoint;
    Vec4 toAim;
    Vec4 targetVelocity;
    Vec4 lead;
    Vec4 velocity;
    Mat3 facing;
    PooledObject* thrown;
    void* args[1];
    PlacedObject* target;
    f32 height;
    if (self->targetObject != NULL && self->aimPart->aimAttachment->hasTarget != 0) {
        if (IsObjectAttached(self->targetObject) == 0 || self->targetObject->state == POOLED_STATE_SETTLING || self->targetObject->state == POOLED_STATE_LANDED) {
            self->targetObject = NULL;
            return;
        }
        height = HOLDER_AIMED_THROW_HEIGHT;
        target = self->targetObject;
    } else {
        target = self->throwTarget;
        height = self->throwHeight;
    }
    thrown = (PooledObject*)self->heldObject;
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
    SetPooledObjectState(thrown, POOLED_STATE_THROWN);
    thrown->flightTarget = (Collider*)target;
    thrown->aimHeight = height;
    SendPointEventToWorldListener((Quad16*)&thrown->worldPos, thrown->throwEventValue);
    args[0] = &thrown;
    TriggerScriptEvent(self, SCRIPT_EVENT_LAUNCHED, 1, args);
}

// Frees an object for the holder (AcquirePooledObject), unless one is fading for it already: of
// the pooled objects resting on the catchers in g_partList, the one that came to rest first
// starts fading and is kept as reservedObject.
void SelectEarliestPooledObject(PooledHolder* self)
{
    ListFrame frame;
    if (self->reservedObject != NULL) return;
    ListedCollisionPart* catcher = (ListedCollisionPart*)g_partList.head;
    PooledObject* earliest = NULL;
    f32 earliestTime = F32_MAX;
    while (catcher != NULL) {
        PooledObject* candidate = FindEarliestPooledChild(catcher);
        catcher = (ListedCollisionPart*)catcher->listLink.next;

        if (candidate != NULL && candidate->stateTime < earliestTime) { earliest = candidate; earliestTime = candidate->stateTime; }
    }
    if (earliest != NULL) { SetPooledObjectState(earliest, POOLED_STATE_FADING); self->reservedObject = earliest; }
}

// The first item in range that is still attached and not resting on a catcher, or null.
PooledObject* FindFirstAttachedPooledObject(PooledHolder* self)
{
    for (s32 i = 0; i < self->collectedCount; ++i) {
        PooledObject* candidate = self->collected[i];
        if (IsObjectAttached(candidate) == 0) continue;
        if (candidate->state == POOLED_STATE_SETTLING) continue;
        if (candidate->state == POOLED_STATE_LANDED) continue;
        return candidate;
    }
    return NULL;
}

// Adds an item's object id to the holder's list (PostLoadPooledHolder looks them up).
void AddPooledHolderItem(PooledHolder* self, s32 itemId)
{
    u32 count = (u32)self->itemIdCount;
    if (count < HOLDER_MAX_ITEMS) {
        self->itemIds[count] = itemId;
        self->itemIdCount = count + 1;
    }
}

// Forgets what is in range: the items and Sly.
void ResetCollectedItems(PooledHolder* self)
{
    self->collectedCount = 0;
    self->playerTouched = 0;
}

// Notes an object in the holder's range: Sly, or one of its own listed items.
void RecordCollectedItem(PooledHolder* self, void* object)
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
        if (count < HOLDER_MAX_ITEMS) {
            self->collected[count] = (PooledObject*)object;
            self->collectedCount = count + 1;
        }
    }
}

// The file's .data, 0x261CC8 to 0x261D04: the globals its functions read.
ObjectLink g_pooledObjectLinks[1] = { { 2, 0x2BC, offsetof(PooledObject, landingClip) } };
f32 g_launchHorizontalSpeed = 500.0f;
f32 g_launchLiftSpeed = 800.0f;
ObjectLink g_takerLinks[3] = { { 4, 0x2B4, offsetof(PooledHolder, aimPart) }, { 4, 0x2B5, offsetof(PooledHolder, aimPartMount) }, { 0, 0x2B6, offsetof(PooledHolder, stateGraph) } };
