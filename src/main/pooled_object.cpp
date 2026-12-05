// SPDX-License-Identifier: CC0-1.0
// 0x14EE40 to 0x1533A8 (its .rodata from 0x249FE0, its .data from 0x261CC8 to 0x261F28): the
// methods of classes 0x46, 0x23, 0x65 and 0x61, the threshold tables of AssistController and the
// display-list writer (PacketWriter, with its base vtable g_packetWriterVtable). Its .rodata ends with
// that vtable at 0x24A100: GCC 2.95 writes a file's vtables after all of its functions' literals
// and jump tables, so PivotActiveSet's jump table after it starts the next file
// (active_set_solver.cpp, which says why its start in the code is a choice). Its .data ends with
// the fifth DMA channel word: DrawPlacedObjectParts' matrix g_unitSquareToClipMatrix, which MultiplyMatrices
// reads with lqc2, is 16-aligned and this file's .data starts at 8 mod 16, so the matrix starts
// the next file's .data. One file between two edges otherwise; it could be several. Its name is
// ours, after its first and largest family, the pooled objects and their holder; the step
// sequence is nearly as large, and none of its families names the whole.
#include "listed_collision_part.h"
#include "common.h"
#include "id_linked_object.h"
#include "game_clock.h"
#include "screen_fade.h"
#include "pickup.h"
#include "hit_kind.h"
#include "player_state.h"
#include "chicken_hunt.h"
#include "asm_func.h"
#include "pooled_object.h"
#include "object_event.h"
#include "masked_collider.h"
#include "world.h"
#include "screen_element.h"
#include "object_link.h"
#include "assist_controller.h"
#include "shapes.h"
#include "list_iter.h"
#include "texture_render_object.h"
#include "step_sequence.h"
#include "animation.h"
#include "attachment.h"
#include "camera.h"
#include "flagged_object.h"
#include "packet_writer.h"
#include "globals.h"
#include "game_progress.h"
#include "threshold_range.h"
#include "pad_record.h"
#include "active_set_solver.h"
#include "buffered_stream.h"
#include "texture_header.h"
#include "range_record.h"
#include "effect_spawner.h"
#include "effect_owner.h"
#include "effect.h"
#include "deferred_request.h"
#include "cursor_animator.h"
#include "texture_table.h"
#include "hit_request.h"
#include "switched_collider.h"
#include "vu0.h"
#include "fpu.h"
#include "object_finder.h"
#include "functions/active_set_solver.h"
#include "functions/agent.h"
#include "functions/arc_element.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/camera.h"
#include "functions/camera_controller.h"
#include "functions/collider.h"
#include "functions/curve_segment.h"
#include "functions/effect_spawner.h"
#include "functions/chicken_hunt.h"
#include "functions/group_marker.h"
#include "functions/main_loop.h"
#include "functions/matrix.h"
#include "functions/movie_player.h"
#include "functions/oscillator.h"
#include "functions/pad_input.h"
#include "functions/path_curve.h"
#include "functions/path_follower.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/screen_element.h"
#include "functions/sound_system.h"
#include "functions/pickup.h"
#include "functions/state_walker.h"
#include "functions/symmetric_solve.h"
#include "functions/text_panel.h"
#include "functions/texture_upload.h"
#include "functions/zone_collider.h"
#include "functions/switched_collider.h"
#include "functions/target_lists.h"
#include "dma_channel.h"
// An entry of a GCC 2.95 vtable as this file defines g_packetWriterVtable (packet_writer.h).
#include "vtable_entry.h"
#include "movie_player.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/warp_menu.h"
#include "functions/world.h"

// Slot 2 of the held record's table, as ReleasePooledHolder calls it.
typedef void (*Held23Slot2Fn)(void* self, s32 arg);

// An entry of a table of functions defined at the end of this file.
typedef void (*Fn_Table)();

typedef void (*ObjFn)(void* self);
typedef void (*ObjPtrFn)(void* self, void* value);

// The caption box as SetStepSequenceState clears its child (CaptionBox::child, +0x324): an unaligned
// store (swl/swr), so a packed view.
struct __attribute__((packed)) CaptionBoxPacked { u8 pad0[0x324]; void* child; };

// An item's link in a list (ObjectList::offset bytes into it): the next and the previous item.
struct ListLink { void* next; void* prev; };

// A word of a step sequence's message, read as an id or a time.
struct KeyRecord;
union MessageWord { s32 i; f32 f; KeyRecord* key; void* p; };

// The message HandleStepSequenceMessage takes.
struct SequenceMessage {
    u32 type;
    MessageWord f4, f8;
    s32 waitsForKey;        // 0x0C: type 3: nonzero waits for waitKey
    s32 waitKey;            // 0x10
    s8* text;
    s32 speakerId;          // 0x18: type 3: the id of the stored speaker that talks
    s32 animationId;        // 0x1C: type 3: an animation (type 2) to play on the speaker, -1 for its own
    s32 subjectId;          // 0x20: type 3: the text panel's subject, -1 for none
    s32 anchorId;           // 0x24: type 3: the camera's anchor object, -1 for the sequence's default
};

// Draws a count between two bounds by the level's assist level (0 gives the first, 1 the second).
struct AssistLerp
{
    static s32 Get(s32 lo, s32 hi)
    {
        f32 s = g_currentLevel->assistLevel;
        if (lo == hi) return hi;
        if (lo < hi) return lo + (s32)(s * ((f32)hi + 0.999f - (f32)lo));
        return hi + (s32)((1.0f - s) * ((f32)lo + 0.999f - (f32)hi));
    }
};

// Other files' data, and this file's, defined at its end.
extern s32 g_screenFadeMode;
extern s32 g_worldLoadFlags;
extern s32 D_00270B30;
extern s32 D_002717A8;
extern ObjectLink g_pooledObjectLinks[1];
extern ObjectLink g_takerLinks[3];
extern f32 g_launchHorizontalSpeed;
extern f32 g_launchLiftSpeed;
extern u16 g_stepWaitButtonMasks[16];
extern u8 g_stepWaitButtonGlyphs[16];
extern s32 g_controlBlockingElementCount;
extern AssistTuning g_assistTuningNormal[2];
extern AssistTuning g_assistTuningKeyFound;
extern AssistTuning g_assistTuningNoCarryOver;
extern DmaChannel* g_vif0Channel;
extern DmaChannel* g_vif1Channel;
extern DmaChannel* g_gifChannel;

// Other files' functions.
extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" u32 GetStringLength(const char* s);
extern "C" s32 ResetDmaController(s32 mode);
extern "C" DmaChannel* GetDmaChannel(u32 index);
extern "C" void SyncDataCache(s32 unused);
extern "C" void StartDmaChain(DmaChannel* ch, void* tadr);
extern void ResetGsPaths();

// This file's functions, called before their definitions.
void UpdateHeldPooledObject(PooledObject* self, f32 dt);
void SetPooledHolderWalkerState(PooledHolder* self, s32 code);
void UpdatePooledHolderAim(PooledHolder* self, s32* state);
s32 AcquirePooledObject(PooledHolder* self);
void ThrowHeldPooledObject(PooledHolder* self);
void SelectEarliestPooledObject(PooledHolder* self);
PooledObject* FindFirstAttachedPooledObject(PooledHolder* self);
void ReadSequenceSteps(void* unused, BufferedStream* stream, s32* outCount, SequenceStep** outArr);
void SetStepSequenceState(StepSequence* self, s32 next);
void HandleStepSequenceMessage(StepSequence* self, SequenceMessage* msg);
s32 TestStepWaitConditions(StepSequence* self);
void SkipRemainingSteps(StepSequence* self);
void RunStepSequence(StepSequence* self);
void ShowStepSequenceText(StepSequence* sequence, SwitchedCollider* host);
void ChooseStepSequenceState(StepSequence* self);
void SetAssistLevel(AssistController* self, f32 level);
void AppendToList(ObjectList* self, void* item);
void RemoveFromList(ObjectList* list, void* item);
s32 IsInList(ObjectList* self, void* item);
s32 IsListEmpty(ObjectList* self);
void ClearPacketBuffer(PacketWriter* self);
void CloseDmaTag(PacketWriter* self);
void SkipDisplayListWriterSlot();

// Initialises the collider and puts the state at -1 (none).
void InitPooledObject(PooledObject* self)
{
    InitCollider(self);
    SetPooledObjectState(self, -1);
}

// Takes the object out of the world's queue (list at 0x1C78), registers it as a collider, and sets
// a flag in its flags, in a different bit when its parent is of kind 0x3A.
void RemoveFromWorldQueue(PooledObject* self)
{
    RegisterCollider(self);
    if (IsInList(&self->world->pooledObjects, self)) RemoveFromList(&self->world->pooledObjects, self);
    if (self->parent != 0 && IsObjectOfKind(self->parent, 0x3A) != 0) {
        self->colliderFlags |= (u64)0x8000 << 28;
    } else {
        self->colliderFlags &= ~((u64)1 << 43);
    }
}

// Removes the object from its parent list, appends it to the world's queue (0x1C78) and sets state
// 0.
void AddToWorldQueue(PooledObject* self)
{
    RemoveObjectFromParentList(self);
    AppendToList(&self->world->pooledObjects, self);
    SetPooledObjectState(self, 0);
}

// Copies the collider part from other but keeps this object's own record at 0x56C.
void CopyPooledObject(PooledObject* self, Collider* other)
{
    PooledKeptPair save = self->keep56C;
    CopyCollider(self, other);
    self->keep56C = save;
}

// Loads the collider, then finds or builds the member group at 0x58C.
void LoadPooledObject(PooledObject* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    FindOrBuildMemberGroup(&self->memberGroup, self);
}

// Passes the notification on; when kind 6 is about the object it watches, forgets it and goes to
// state 4.
void HandlePooledObjectNotification(PooledObject* self, s32 kind, void* msg)
{
    HandlePlacedObjectNotification(self, kind, msg);
    if (kind == 6) {
        if (msg == self->watched) {
            self->watched = 0;
            SetPooledObjectState(self, 4);
        }
    }
}

// Starts the placed object and resolves its links through the pooled object's link table.
void StartPooledObject(PooledObject* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 1, g_pooledObjectLinks);
}

// Per-frame update: collider update, then by state. State 2 (held) updates as a held object; state
// 4 moves to 5 after the delay once the player no longer holds its parent.
void UpdatePooledObject(PooledObject* self, f32 dt)
{
    UpdateCollider(self, dt);
    switch (self->state) {
    case 0:
    case 1:
    case 3:
    case 5:
        break;
    case 2:
        UpdateHeldPooledObject(self, dt);
        break;
    case 4:
        if (self->delay < g_gameClock.time - self->stateTime) {
            if (g_player == 0 || self->parent != g_player->heldObject)
                SetPooledObjectState(self, 5);
        }
        break;
    }
}

// Changes the state (no-op when equal), stamps stateTime with the game time and, on leaving state
// 2, clears the held-object fields. State 5 starts the fade-out.
void SetPooledObjectState(PooledObject* self, s32 state)
{
    if (self->state != state) {
        if (self->state != 2) {
            self->state = state;
        } else {
            self->holderBits = 0;
            self->flightTimeBits = 0;
            self->holdHeightBits = 0;
            self->taker = 0;
            self->state = state;
        }
        self->stateTime = g_gameClock.time;
        if (state == 5) {
            (void)FadeOutPlacedObject(self, self->fadeOutTime);
        }
    }
}

// The owner-message callback of a pooled object's launch: gives the other object, through its
// slot 36, the pooled object's horizontal direction (its velocity with z cleared, unit length,
// or X when it has none) times g_launchHorizontalSpeed plus g_launchLiftSpeed upward; a kind-7 object is put in
// state 0x2B.
// As ApplyChildGroupKnockback: the unit vector is stored through a pointer as a structure and
// the weights are read as the floats themselves, so the first weight's load does not wait for
// that store in sched2 (docs/toolchain/sched1.md, "Why the arms' stores cannot be written
// plainly").
void LaunchObjectFromPooledObject(PlacedObject* self, PlacedObject* other)
{
    Vec4 away = self->velocity;
    away.z = 0.0f;
    Vec4* awayPtr = &away;
    Vec4 push;
    *(Vu0::Vec*)awayPtr = Vu0::NormalizeOr(Vu0::Vec::Of(away), Vu0::Vec::Of(g_unitXVector));
    const PlacedObjectDescriptor* desc = other->desc02();
    Vu0::Q(push) = Vu0::MulXSum(Vu0::Q(away), Vu0::ScalarAtValue(g_launchHorizontalSpeed), Vu0::Q(g_unitZVector), Vu0::ScalarAtValue(g_launchLiftSpeed));
    desc->setVelocity(other, &push);
    if (IsObjectOfKind(other, 7) != 0) {
        SetPlayerState((Player*)other, 4, 0x2B);
    }
}

// What a group member's slot 0x7C is told when a held object lands (UpdateHeldPooledObject).
struct HeldLandEvent {
    s32 kind;               // 0x00: 4
    u8 pad04[0x20 - 0x04];
    Vec4 pos;              // 0x20
};

// Per-frame update of a held pooled object: finds the part it touches and reacts. When it is the
// player (and not in state 6 with target mode 2) it asks the player to take the object; when it is
// another pooled holder (class 0x3A) it plays a sound, rumbles the pad, and frees the earliest
// child if the holder is full.
void UpdateHeldPooledObject(PooledObject* self, f32 dt)
{
    typedef Vu0::Vec Vec;
    Collider* touched = (Collider*)FindContactingPart(self);
    if (touched != 0) {
        s32 lands = 1;
        // Sly (unless in a barrel) takes a knockback hit that launches him.
        if (touched == (Collider*)g_player && (g_player->state != PLAYER_STATE_CONTEXT || g_player->contextMode != PLAYER_CONTEXT_MODE_BARREL)) {
            HitRequest request;
            InitHitRequest(&request, HIT_KIND_KNOCKBACK, self);
            request.callback = (void (*)())LaunchObjectFromPooledObject;
            ((s32 (*)(void*, void*))((void**)g_player->desc)[0x140 / 4])(g_player, &request);
        } else if (IsObjectOfKind(touched, 0x3A)) {
            // A class 0x3A part catches it: a sound and a rumble, room made by freeing the
            // earliest object it holds, then this one settles on it (playing its watched clip).
            StartSoundEffect(0x34, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            if (g_player != 0 && g_player->heldObject == touched) {
                StartPadRecordPattern(&g_padRecord, 4, 0.25f);
            }
            if (!(CountHeldPooledChildren(touched) < ((ListedCollisionPart*)touched)->heldLimit)) {
                PooledObject* earliest = FindEarliestPooledChild((PooledObject*)touched);
                if (earliest != 0) {
                    SetPooledObjectState(earliest, 5);
                }
            }
            ((ObjPtrFn)((void**)self->desc)[0x64 / 4])(self, touched);
            ((ObjPtrFn)((void**)self->desc)[0x90 / 4])(self, (void*)&g_zeroVector);
            ((ObjPtrFn)((void**)self->desc)[0x94 / 4])(self, (void*)&g_zeroVector);
            SetColliderAnchors(self, 3, 0, 3, 0);
            SetPooledObjectState(self, 4);
            if (self->watchedAnimation != 0) {
                CreateAnimationPlayerWithoutPresetTargets((Animation*)self->watchedAnimation, self, 0.0f, 1.0f, 0, (AnimationPlayer**)&self->watched);
                if (self->watched != 0) {
                    SetPooledObjectState(self, 3);
                }
            }
            lands = 0;
        } else if (IsObjectOfKind(touched, 0x46)) {
            // Another pooled object that has landed: both go.
            switch (((PooledObject*)touched)->state) {
            case 0:
            case 1:
            case 2:
                break;
            case 3:
            case 4:
            case 5:
                lands = 0;
                ((ObjPtrFn)((void**)touched->desc)[0x64 / 4])(touched, 0);
                ((ObjFn)((void**)touched->desc)[0x1C / 4])(touched);
                break;
            }
        } else {
            // Anything else gets an event.
            ObjectEvent ev;
            ev.Clear();
            ev.target = touched;
            ev.pos = self->worldPos;
            ev.velocity = self->velocity;
            ev.source = self;
            DeliverObjectEvent(&ev, 0, 0);
        }
        // Landing: a sound, a point event for the listeners, and the object goes.
        if (lands) {
            StartSoundEffect(0x33, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            void* group = self->memberGroup;
            if (group != 0) {
                HeldLandEvent ev;
                ev.kind = 4;
                ev.pos = self->worldPos;
                ((ObjPtrFn)((void**)*(void**)group)[0x7C / 4])(group, &ev);
            } else {
                SendPointEventToWorldListener((Quad16*)&self->worldPos, self->landEventValue);
            }
            ((ObjPtrFn)((void**)self->desc)[0x64 / 4])(self, 0);
            ((ObjFn)((void**)self->desc)[0x1C / 4])(self);
        }
        return;
    }
    if (g_player != 0 && g_player->state == PLAYER_STATE_HURT) {
        return;
    }
    // In flight: home on a point above its target, aimed where the target will be.
    Vec4 at;
    Vec4 dir;
    Mat3 basis;
    at = self->holder->worldPos;
    at.z = at.z + self->holdHeight;
    f32 leadTime = Vu0::Distance(at, self->worldPos) / self->holdSpeed;
    f32 lo = 0.0f;
    f32 hi = 0.25f;
    if (leadTime < lo) {
        leadTime = lo;
    } else if (hi < leadTime) {
        leadTime = hi;
    }
    ComputeObjectFrameAtTime(self->holder, 0, leadTime, &at, 0, 0, 0);
    at.z = at.z + self->holdHeight;
    u128 speedScalar = Vu0::ScalarAt(self->holdSpeed);
    Vu0::Set(dir, Vu0::MulX(Vu0::NormalizeOr(Vu0::Sub(Vec::Of(at), Vec::Of(self->worldPos)), Vec::Of(g_zeroVector)).q, speedScalar));
    ((ObjPtrFn)((void**)self->desc)[0x90 / 4])(self, &dir);
    BuildBasisFromX(&dir, &basis);
    ((ObjPtrFn)((void**)self->desc)[0x88 / 4])(self, &basis);
}

// Initialises the player-flagged collider and puts the template id at -1.
void InitPooledHolder(PooledHolder* self)
{
    InitPlayerFlaggedCollider(self);
    self->templateId = -1;
}

// Notification handler of the holder: after the placed object's handling, when the holder's state
// walker (message kind 0x14) reaches key 0x2B7 it destroys the walker if the holder holds
// something, otherwise resets its aim attachment and the two poses.
void HandlePooledHolderNotification(PooledHolder* self, s32 kind, void* msg)
{
    s32 result;

    HandlePlacedObjectNotification(self, kind, msg);
    if (kind == 0x14) {
        if (msg == self->walker) {
            GetStateWalkerTargetKey((StateWalker*)msg, &result);
            if (result == 0x2B7) {
                if (self->hold != 0) {
                    DestroyStateWalker((StateWalker*)self->walker);
                    self->walker = 0;
                } else {
                    ((HeldAimAttachment*)self->aimPart->aimAttachment)->hold = 1;
                    ((HeldAimAttachment*)self->aimPart->aimAttachment)->aimAtTarget = 0;
                    self->aimPart->desc02()->setPosition(self->aimPart, &self->aimPart->initialPos);
                    self->aimPart->desc02()->setRotation(self->aimPart, &self->aimPart->initialRot);
                    self->aimPartMount->desc02()->setRotation(self->aimPartMount, &self->aimPartMount->initialRot);
                }
            }
        }
    }
}

// After loading, resolves each stored id in itemIds to an object and adds those of kind 0x41 to
// the holder's list of items (items).
void PostLoadPooledHolder(PooledHolder* self)
{
    s32 i = 0;
    PostLoadPlacedObject(self);
    if (self->itemIdCount > 0) {
        do {
            void* item = FindFirstObjectByIdMode4(self->world, self->itemIds[i], self);
            if (item != 0) {
                if (IsObjectOfKind((BaseObject*)item, 0x41) != 0) {
                    s32 n = self->itemCount;
                    self->items[n] = item;
                    self->itemCount = n + 1;
                }
            }
            i++;
        } while (i < self->itemIdCount);
    }
}

// Copies the player's rig object into the holder's throw target, if there is a player.
void SyncPooledHolderWithPlayer(PooledHolder* self)
{
    if (g_player != 0) {
        self->throwTarget = (s32)g_player->rigObject;
    }
}

// Start of a pooled holder: starts the collider, resolves its links, then takes the template object
// (looked up by templateId), saves its pose and parent and makes copies of it, up to cnt in all,
// which are started too.
void StartPooledHolder(PooledHolder* self)
{
    StartMaskedCollider(self);
    ResolveObjectLinks(self, 3, g_takerLinks);
    // Copy the template object up to cnt times into the pool, then park the template too.
    ((HeldAimAttachment*)self->aimPart->aimAttachment)->hold = 1;
    PlacedObject* original = (PlacedObject*)FindFirstObjectByIdMode1(self->world, self->templateId, self);
    *(Quad16*)&self->savedPose[0] = *(Quad16*)&original->initialPos;
    *(Quad16*)&self->savedPose[1] = *(Quad16*)&original->initialRot.r[0];
    *(Quad16*)&self->savedPose[2] = *(Quad16*)&original->initialRot.r[1];
    *(Quad16*)&self->savedPose[3] = *(Quad16*)&original->initialRot.r[2];
    self->savedParent = original->parent;
    s32 i = 1;
    if (i < self->cnt) {
        do {
            BaseObject* copy = (BaseObject*)CreateObjectCopy(original, original->world, 0);
            if (copy->desc->postLoad != 0) {
                copy->desc->postLoad(copy);
            }
            i++;
            copy->desc->start(copy);
            copy->desc->removeFromParent(copy);
        } while (i < self->cnt);
    }
    original->desc->reparent(original, 0);
    original->desc->removeFromParent(original);
    AppendQueuedCall(self->world, (void*)(void (*)(void*))SyncPooledHolderWithPlayer, self, 0, 0);
    self->walker = CreateStateWalker((StateGraph*)self->stateGraph, self, 0x2B7, 1);
}

// Per-frame update of a pooled holder: updates the collider and, when it holds nothing and has a
// throw target and state walker, moves the walker between its states (0x2B7 to 0x2BB) by whether it
// has an object, collected ones and an aim.
void UpdatePooledHolder(PooledHolder* self, f32 dt)
{
    s32 st[2];
    UpdateMaskedCollider(self, dt);
    if (self->hold == 0 && self->throwTarget != 0 && self->walker != 0) {
        GetStateWalkerCurrentKey((StateWalker*)self->walker, &st[0]);
        GetStateWalkerTargetKey((StateWalker*)self->walker, &st[1]);
        if (st[1] == -1) st[1] = st[0];
        if (st[0] == st[1]) {
            // 0x2B7 idle, 0x2B8 Sly near, 0x2B9 items collected, 0x2BA and 0x2BB throw.
            switch (st[0]) {
            case 0x2B7:
                if (self->playerTouched != 0) st[1] = 0x2B8;
                else if (self->collectedCount > 0) st[1] = 0x2B9;
                break;
            case 0x2B8:
                if (self->playerTouched == 0) {
                    if (self->collectedCount > 0) st[1] = 0x2B9;
                    else st[1] = 0x2B7;
                } else {
                    UpdatePooledHolderAim(self, &st[1]);
                }
                break;
            case 0x2B9:
                if (self->playerTouched != 0) st[1] = 0x2B8;
                else if (self->collectedCount <= 0) st[1] = 0x2B7;
                else UpdatePooledHolderAim(self, &st[1]);
                break;
            case 0x2BA:
                ThrowHeldPooledObject(self);
                st[1] = 0x2B8;
                break;
            case 0x2BB:
                ThrowHeldPooledObject(self);
                st[1] = 0x2B9;
                break;
            }
            if (st[1] != st[0]) SetPooledHolderWalkerState(self, st[1]);
        }
    }
}

// A kind 0x46 object the holder has taken always may contact; anything else uses the collider test.
s32 TestPooledHolderMayContact(PooledHolder* self, Collider* other)
{
    if (IsObjectOfKind(other, 0x46) != 0) {
        if (((PooledObject*)other)->taker == self) {
            return 1;
        }
    }
    return TestCollidersMayContact(self, other);
}

// Lets go of the held object (two of its methods are called), sends the state walker to 0x2B7 and
// destroys it once it gets there, and calls slot 2 of the aim attachment with 7.
void ReleasePooledHolder(PooledHolder* self)
{
    s32 status;

    if (self->heldObject != 0) {
        self->heldObject->desc->reparent(self->heldObject, 0);
        self->heldObject->desc->removeFromParent(self->heldObject);
    }
    if (self->walker != 0) {
        TeleportStateWalker((StateWalker*)self->walker, 0x2B7);
        GetStateWalkerCurrentKey((StateWalker*)self->walker, &status);
        if (status == 0x2B7) {
            DestroyStateWalker((StateWalker*)self->walker);
            self->walker = 0;
        }
    }
    {
        HeldAimAttachment* aim = (HeldAimAttachment*)self->aimPart->aimAttachment;
        ((Held23Slot2Fn)aim->vtbl[2])(aim, 7);
    }
    HandleMaskedColliderActivation(self);
}

// Asks the holder's state walker to move to state code unless it is already there (or heading
// there). Leaving 0x2B7 clears a field of the aim attachment; codes 0x2B8 and 0x2B9 set its aim
// flag.
void SetPooledHolderWalkerState(PooledHolder* self, s32 code)
{
    s32 current;

    GetStateWalkerTargetKey((StateWalker*)self->walker, &current);
    if (current == -1) {
        GetStateWalkerCurrentKey((StateWalker*)self->walker, &current);
    }
    if (code == current) {
        return;
    }
    if (current == 0x2B7) {
        ((HeldAimAttachment*)self->aimPart->aimAttachment)->hold = 0;
    }
    if (code < 0x2BA) {
        if (code >= 0x2B8) {
            ((HeldAimAttachment*)self->aimPart->aimAttachment)->aimAtTarget = (code == 0x2B9);
            if (!((u32)(current - 0x2BA) < 2)) {
                self->acquireTime = 0;
            }
        }
    }
    SetStateWalkerTarget((StateWalker*)self->walker, code);
}

// Per-frame aim and take step of the holder: in state 0x2B8 it takes a pooled object once the
// acquire delay (seconds) has passed and moves to 0x2BA; otherwise it picks an attached target,
// points its aim attachment at it and, after the delay, takes an object and moves to 0x2BB.
void UpdatePooledHolderAim(PooledHolder* self, s32* state)
{
    if (*state == 0x2B8) {
        ((HeldAimAttachment*)self->aimPart->aimAttachment)->aimAtTarget = 0;
        if (self->acquireDelay < g_gameClock.time - self->acquireTime) {
            if (AcquirePooledObject(self)) {
                *state = 0x2BA;
            }
        }
        return;
    }
    if (self->targetObject == 0 || IsObjectAttached(self->targetObject) == 0
        || self->targetObject->state == 3 || self->targetObject->state == 4) {
        self->targetObject = FindFirstAttachedPooledObject(self);
    }
    if (self->targetObject == 0) {
        return;
    }
    AssignAimTarget((AimAttachment*)self->aimPart->aimAttachment, self->targetObject, (Vec4*)&g_zeroVector);
    if (self->acquireDelay < g_gameClock.time - self->acquireTime) {
        if (AcquirePooledObject(self)) {
            *state = 0x2BB;
        }
    }
}

// Takes the first object from the world's free pooled-object list for the holder: it is placed at
// the holder's saved pose with zero velocity and made held (state 1). Returns 1 when the holder has
// one already or now, 0 when none is free.
s32 AcquirePooledObject(PooledHolder* self)
{
    PooledObject* object;

    if (self->heldObject != 0) {
        return 1;
    }
    if (self->reservedObject != 0) {
        if (self->reservedObject->state != 5) {
            self->reservedObject = 0;
        }
    }
    if (IsListEmpty(&self->world->pooledObjects) != 0 || self->reservedObject != 0) {
        SelectEarliestPooledObject(self);
        return 0;
    }
    object = (PooledObject*)self->world->pooledObjects.head;
    object->taker = self;
    object->desc->addToParent(object);
    object->desc->reparent(object, self->savedParent);
    SetColliderAnchors(object, 3, 0, 3, 0);
    object->desc03()->setPosition(object, &self->savedPose[0]);
    object->desc03()->setRotation(object, (Mat3*)&self->savedPose[1]);
    object->desc03()->setVelocity(object, (Vec4*)&g_zeroVector);
    object->desc03()->setSpin(object, (Vec4*)&g_zeroVector);
    SetPooledObjectState(object, 1);
    self->heldObject = object;
    self->acquireTime = g_gameClock.time;
    return 1;
}

// Throws the object the holder holds: the speed and source are those of the aim target (speed 15)
// if it has one that is still attached, otherwise the holder's own; it works out the direction and
// the velocity, hands the object to it, sets its throw speed and flight time and sends the holder's
// script event.
void ThrowHeldPooledObject(PooledHolder* self)
{
    Vec4 pos;
    Vec4 toTarget;
    Vec4 dir;
    Vec4 step;
    Vec4 vel;
    Mat3 basis;
    PooledObject* thrown;
    void* args[1];
    PlacedObject* source;
    f32 speed;
    // Throw at the aimed target if it is still there, else at the throw target (Sly's rig).
    if (self->targetObject != 0 && ((HeldAimAttachment*)self->aimPart->aimAttachment)->aimAtTarget != 0) {
        if (IsObjectAttached(self->targetObject) == 0 || self->targetObject->state == 3 || self->targetObject->state == 4) {
            self->targetObject = 0;
            return;
        }
        speed = 15.0f;
        source = self->targetObject;
    } else {
        source = (PlacedObject*)self->throwTarget;
        speed = self->defaultThrowSpeed;
    }
    thrown = (PooledObject*)self->heldObject;
    self->targetObject = 0;
    self->heldObject = 0;
    thrown->desc->reparent(thrown, 0);
    SetColliderAnchors(thrown, 0, 0, 0, 0);
    if (thrown->baseAttachment != 0) {
        typedef void (*AttachedFn)(void* self, s32 arg);
        void* att = thrown->baseAttachment;
        (*(AttachedFn**)att)[2](att, 7);
    }
    // Lead the target by its velocity over the flight time, then launch at the hold speed.
    pos = source->worldPos;
    pos.z += speed;
    Vu0::Q(toTarget) = Vu0::Sub(Vu0::Q(pos), Vu0::Q(thrown->worldPos));
    BuildBasisFromX(&toTarget, &basis);
    thrown->desc02()->setRotation(thrown, &basis);
    f32 len = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(toTarget)));
    thrown->flightTime = len / thrown->holdSpeed;
    TransformDirectionBetweenFrames(source->root, 0, &source->root->velocity, &dir);
    Vu0::Q(step) = Vu0::MulX(Vu0::Q(dir), Vu0::ScalarAt(thrown->flightTime));
    Vu0::Q(pos) = Vu0::Add(Vu0::Q(pos), Vu0::Q(step));
    Vu0::Q(toTarget) = Vu0::Sub(Vu0::Q(pos), Vu0::Q(thrown->worldPos));
    f32 len2 = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(toTarget)));
    thrown->flightTime = len2 / thrown->holdSpeed;
    Vu0::Q(toTarget) = Vu0::DivX(Vu0::Q(toTarget), Vu0::Length(Vu0::Q(toTarget)));
    Vu0::Q(vel) = Vu0::MulX(Vu0::Q(toTarget), Vu0::ScalarAt(thrown->holdSpeed));
    thrown->desc02()->setVelocity(thrown, &vel);
    SetPooledObjectState(thrown, 2);
    thrown->holder = (Collider*)source;
    thrown->holdHeight = speed;
    SendPointEventToWorldListener((Quad16*)&thrown->worldPos, thrown->throwEventValue);
    args[0] = &thrown;
    TriggerScriptEvent(self, 0xD, 1, args);
}

// Unless an object is already reserved, picks the pooled child in the part list with the earliest
// stateTime, puts it in state 5 and keeps it as the holder's reservedObject.
void SelectEarliestPooledObject(PooledHolder* self)
{
    ListFrame frame;
    if (self->reservedObject != 0) return;
    PooledObject* current = (PooledObject*)g_partList.head;
    PooledObject* best = 0;
    f32 minimum = 3.4028235e+38f;
    while (current != 0) {
        PooledObject* candidate = FindEarliestPooledChild(current);
        current = current->next;

        if (candidate != 0 && candidate->stateTime < minimum) { best = candidate; minimum = candidate->stateTime; }
    }
    if (best != 0) { SetPooledObjectState(best, 5); self->reservedObject = best; }
}

// Gives the first collected pooled object that is attached and not in self 3 or 4, or null.
PooledObject* FindFirstAttachedPooledObject(PooledHolder* self)
{
    for (s32 i = 0; i < self->collectedCount; ++i) {
        PooledObject* candidate = (PooledObject*)self->collected[i];
        if (IsObjectAttached(candidate) == 0) continue;
        if (candidate->state == 3) continue;
        if (candidate->state == 4) continue;
        return candidate;
    }
    return 0;
}

// Appends an itemId id to the holder's list (at most 8).
void AddPooledHolderItem(PooledHolder* self, s32 itemId)
{
    u32 n = (u32)self->itemIdCount;
    if (n < 8) {
        self->itemIds[n] = itemId;
        self->itemIdCount = n + 1;
    }
}

// Empties the collected array and clears the flag at 0x7B0.
void ResetCollectedItems(PooledHolder* self)
{
    self->collectedCount = 0;
    self->playerTouched = 0;
}

// Called with an item the holder touched: kind 7 sets the holder's flag at 0x7B0, and a kind 0x41
// item that is one of its own listed items is added to the collected array (at most 8).
void RecordCollectedItem(PooledHolder* self, void* event)
{
    if (IsObjectOfKind((BaseObject*)event, 7)) {
        self->playerTouched = 1;
        return;
    }
    if (!IsObjectOfKind((BaseObject*)event, 0x41)) {
        return;
    }
    s32 found = 0;
    for (s32 i = 0; i < self->itemCount; i++) {
        if (self->items[i] == event) {
            found = 1;
            break;
        }
    }
    if (found) {
        u32 count = self->collectedCount;
        if (count < 8) {
            self->collected[count] = event;
            self->collectedCount = count + 1;
        }
    }
}

// Initialises the placed object, sets a flag and puts both target ids at -1 (unset).
void InitStepSequence(StepSequence* self)
{
    InitPlacedObject(self);
    self->flags |= ((u64)0x8000u << 17);
    self->cameraAnchorId = -1;
    self->playedSlotIndex = -1;
}

// Loads the placed object, then the step records into count and steps.
void LoadStepSequence(StepSequence* self, BufferedStream* stream)
{
    LoadPlacedObject(self, stream);
    ReadSequenceSteps(self, stream, &self->stepCount, (SequenceStep**)&self->steps);
}

// Reads a step sequence's steps from the stream: a count byte, then per step (0x28 bytes) a type
// byte and the fields that type has (key blocks, 16-bit ids, floats).
void ReadSequenceSteps(void* unused, BufferedStream* stream, s32* outCount, SequenceStep** outArr)
{
    s32 i = 0;
    *outCount = ReadBufferedS8(stream);
    *outArr = (SequenceStep*)AllocateZeroedFrontMemory(*outCount * 0x28);
    for (i = 0; i < *outCount; i++) {
        SequenceStep* step = (SequenceStep*)((u8*)*outArr + i * 0x28);
        step->type = ReadBufferedS8(stream);
        switch (step->type) {
        case 0:
        case 7:
            ReadOptionalBufferedBlock(stream, (u8**)&step->w4);
            break;
        case 1:
        case 2:
            step->w4 = ReadBufferedS16(stream);
            step->w8 = ReadBufferedS16(stream);
            break;
        case 3:
            *(f32*)&step->w4 = ReadBufferedFloat(stream);
            *(f32*)&step->w8 = ReadBufferedFloat(stream);
            step->wC = ReadBufferedU8(stream);
            step->w10 = ReadBufferedU8(stream);
            step->w18 = ReadBufferedS16(stream);
            step->w1C = ReadBufferedS16(stream);
            step->w20 = ReadBufferedS16(stream);
            step->w24 = ReadBufferedS16(stream);
            ReadBufferedString(stream, (u8**)step->w14);
            break;
        case 4:
            step->w4 = ReadBufferedS16(stream);
            break;
        }
    }
}

// Starts the placed object; resolves the sequence's target slot (its own id if none was set) from
// the current entry, falling back to the stored default.
void StartStepSequence(StepSequence* self)
{
    StartPlacedObject(self);
    if (self->playedSlotIndex == -1) {
        self->playedSlotIndex = self->id;
    }
    void* slot = GetIndexedTargetSlot(g_currentLevel, self->playedSlotIndex);
    self->playedSlot = slot;
    if (!slot) {
        self->playedSlot = self->ownPlayedSlot;
    }
}

// Puts the sequence in mode 1.
void SetStepSequenceModeOne(StepSequence* self)
{
    self->mode = 1;
}

// Puts the sequence in mode 2 [inference: the camera mode].
void SetStepSequenceCameraMode(StepSequence* self)
{
    self->mode = 2;
}

// Reads the word the sequence's target points at.
void ReadSequenceTarget(StepSequence* self, s32* value)
{
    *value = *(s32*)self->playedSlot;
}

// Writes a word through the sequence's target pointer.
void WriteSequenceTarget(StepSequence* self, s32 value)
{
    *(s32*)self->playedSlot = value;
}

// Moves the step sequence to a new state, first undoing what the old one set up (the hint glyph's
// owner for 5, the count of waiting sequences for 1, the voice and target flag for 3), then setting
// up the new state.
void SetStepSequenceState(StepSequence* self, s32 next)
{
    s32 cur = self->state;
    if (next == cur) {
        return;
    }
    // Undo the old state.
    switch (cur) {
    // 5: showing its hint glyph.
    case 5:
        if (g_hintGlyphElement.owner == self) {
            g_hintGlyphElement.owner = 0;
        }
        break;
    // 1: waiting to run, holding the player's control unless in mode 1.
    case 1:
        if (self->mode != cur) {
            g_controlBlockingElementCount = g_controlBlockingElementCount - 1;
        }
        break;
    // 3: running its steps (camera, voice, volume dip in mode 2).
    case 3:
        *(s32*)self->playedSlot = 1;
        StopStreamVoice();
        TriggerScriptEvent(self, 0x15, 0, 0);
        if (self->mode == 2) {
            RemoveCameraControllers(g_camera, 0xF, 6, &g_camera->targetController, 0, 0);
            ReleasePadSelectFlag(g_currentWorld);
        }
        (void)PopStackValue(&g_camera->targetController);
        if ((self->waitFlags & 0x10) != 0 && self->animationPlayer != 0) {
            StopAnimationPlayer(self->animationPlayer);
        }
        if (self->mode == 2 && self->dimsVolume != 0) {
            f32 factor = 1.0f;
            SetVolumeChannelFactor(9, 0, factor);
            SetVolumeChannelFactor(9, 1, factor);
        }
        break;
    // 4: closing its caption.
    case 4:
        ((CaptionBoxPacked*)&g_typedTextCaptionBox)->child = 0;
        SetTextPanelState(&g_typedTextCaptionBox, 0);
        break;
    }
    // Set up the new one.
    switch (next) {
    case 5:
        if (g_hintGlyphElement.owner != 0) {
            SetStepSequenceState(g_hintGlyphElement.owner, 0);
        }
        g_hintGlyphElement.owner = self;
        self->state = next;
        break;
    case 1:
        if (self->mode != next) {
            g_controlBlockingElementCount = g_controlBlockingElementCount + 1;
        }
        self->state = next;
        break;
    case 3:
        self->stepIndex = -1;
        self->waitFlags = 0;
        if (self->mode == 2) {
            PushStackValue(&g_camera->targetController, 4);
            PushCameraController(g_camera, 6, &g_camera->targetController, 0, 0);
            AcquirePadSelectFlag(g_currentWorld);
            SetTextPanelSubject(&g_typedTextCaptionBox, 0);
            if (self->dimsVolume != 0) {
                f32 factor = 0.6f;
                SetVolumeChannelFactor(9, 0, factor);
                SetVolumeChannelFactor(9, 1, factor);
            }
        } else {
            PushStackValue(&g_camera->targetController, 3);
            if (self->mode == 0) {
                if (self->cameraAnchorId != -1) {
                    g_camera->targetController.anchorObject = FindFirstObjectByIdMode4(self->world, self->cameraAnchorId, 0);
                } else {
                    g_camera->targetController.anchorObject = 0;
                }
            }
        }
        self->state = next;
        break;
    case 4:
        SetArcTarget(&g_leftArcElement, 0);
        SetArcSpecialObject(&g_leftArcElement, 0);
        SetArcTarget(&g_rightArcElement, 0);
        SetArcSpecialObject(&g_rightArcElement, 0);
        self->state = next;
        break;
    default:
        self->state = next;
        break;
    }
    self->stateTime = g_gameClock.time;
}

// Per-frame update of a step sequence: updates the placed object, drops back to state 0 when a
// caption, the timer or a voice is in the way, then (looks like) checks the active controller's
// buttons for a skip, tests the wait conditions, advances the steps and sets the next state.
void UpdateStepSequence(StepSequence* self, f32 dt)
{
    s32 interact[2];
    s32 nextState;
    SwitchedCollider* host;

    UpdatePlacedObject(self, dt);
    // A timer caption, a locked voice or a fade-out sends a waiting sequence back to idle.
    if (!(g_timerCaption.state < 2 && g_timerCaption.pressed == 0 && IsStreamVoiceLocked() == 0 && g_screenFadeMode != SCREEN_FADE_MODE_FADING_OUT)) {
        s32 st = self->state;
        switch (st) {
        case 1:
        case 5:
        case 6:
            SetStepSequenceState(self, 0);
            return;
        }
    }
    // What the active collider (Sly) allows: interact[0] to show the hint, [1] to start.
    FillMemory(interact, 0, 8);
    host = (SwitchedCollider*)GetActiveSwitchedCollider();
    if (IsTopCameraController(&g_camera->baseController) != 0) {
        interact[1] = 0;
        interact[0] = 0;
    } else if (host != 0) {
        host->desc05()->getInteractFlags(host, self, interact);
    } else {
        interact[1] = 1;
    }
    nextState = self->state;
    switch (nextState) {
    // Idle: start a pending run when allowed.
    case 0:
        if (self->startPending != 0) {
            if (g_screenFadeMode == SCREEN_FADE_MODE_IDLE && interact[1] != 0) {
                self->startPending = 0;
                ChooseStepSequenceState(self);
                nextState = self->state;
            }
        }
        break;
    // Hint shown or hidden as allowed, timing out after 5 s.
    case 5:
        if (interact[0] == 0) {
            nextState = 6;
            break;
        }
        goto timer;
    case 6:
        if (interact[0] != 0) {
            nextState = 5;
            break;
        }
        goto timer;
    // Waiting: show the text when no other sequence runs (skipping one that may be skipped).
    case 1:
        if (interact[1] != 0) {
            StepSequence* active = g_activeStepSequence;
            if (active == 0) {
                ShowStepSequenceText(self, host);
                nextState = self->state;
            } else if (active != self) {
                if (active->otherSkipBlocked == 0 && active->state == 3) {
                    SkipRemainingSteps(active);
                }
            }
            break;
        }
    timer:
        if (g_gameClock.time - self->stateTime >= 5.0f) nextState = 0;
        break;
    // Running: done after the last step, or on a fade-out.
    case 3:
        if (self->mode != 2) {
            if (!(self->stepIndex < self->stepCount) || g_screenFadeMode == SCREEN_FADE_MODE_FADING_OUT) {
                PopStackElement(&g_elementStack);
                nextState = self->state;
            }
        }
        break;
    // Closing: idle once the captions are gone.
    case 4:
        if (D_00270B30 == 0) {
            if (D_002717A8 == 0) nextState = 0;
        }
        break;
    }
    SetStepSequenceState(self, nextState);
    switch (self->state) {
    case 0:
    case 1:
    case 2:
    case 4:
    case 5:
    case 6:
        break;
    case 3:
        RunStepSequence(self);
        break;
    }
}

// Handles one message of a step sequence (a scripted run of steps that shows captions, plays
// voice lines and starts movies), by the message's type. self->waitFlags collects the things the
// sequence must wait for before its next step (probably cleared as each finishes elsewhere).
//  0: opens the key record in the message and waits for it (flag 0x01).
//  1, 2: look up up to two caption speaker objects by id (type 0x104, -1 means none; searched
//     under the sequence's root or itself), send the first speaker's state walker to state 0x34C,
//     and set the speaker as the target and the second as the special object of the left (1,
//     arc g_leftArcElement, stored in leftSpeaker, wait 0x02) or right (2, arc g_rightArcElement, rightSpeaker, wait 0x04) arc.
//  3: a caption step. Picks which stored speaker the id in the message names and fades that
//     speaker's arc in and the other out; finds an animation (type 2 by id, wait 0x10, or else
//     type 1 id 0x54A of the speaker) and starts it on the speaker as a player (animationPlayer) with a
//     record callback; if the message has text, sets it in the typed-text caption box, coloured
//     with the speaker's colour (grey 0x80808080 if none), with a typing speed of (length + 10)
//     over the duration (the animation's length or the message's time; 15 chars/s if no duration)
//     (wait 0x20); sets the panel's value percent if given (wait 0x40); sets a time deadline
//     (wait 0x80) and a subject object; sets the camera's anchor object from the message or the
//     sequence's own default (cameraAnchorId); waits for a key if asked (wait 0x100); always waits 0x08.
//  4: triggers script event 0x10 with the message's payload; 5, 6: show and hide the world's
//     counted screen element; 7: queues a movie on the movie player.
void HandleStepSequenceMessage(StepSequence* self, SequenceMessage* msg)
{
    IdLinkedObject* speaker;
    IdLinkedObject* partner;
    s32 animId;
    BaseObject* anim;
    f32 duration;
    s8* caption;
    switch (msg->type) {
    // 0: open a key record.
    case 0:
        OpenKeyRecord(msg->f4.key);
        self->waitFlags |= 1;
        break;
    // 1, 2: the left or right speaker portrait.
    case 1:
    case 2:
        if (msg->f4.i != -1) {
            speaker = (IdLinkedObject*)FindFirstObjectById(self->world, 0x104, msg->f4.i, self->root ? self->root : self);
        } else {
            speaker = 0;
        }
        if (msg->f8.i != -1) {
            partner = (IdLinkedObject*)FindFirstObjectById(self->world, 0x104, msg->f8.i, self->root ? self->root : self);
        } else {
            partner = 0;
        }
        if (speaker && speaker->link) {
            SetStateWalkerTarget(speaker->link, 0x34C);
        }
        switch (msg->type) {
        case 1:
            SetArcTarget(&g_leftArcElement, speaker);
            SetArcSpecialObject(&g_leftArcElement, partner);
            self->leftSpeaker = speaker;
            if (speaker) {
                self->waitFlags |= 2;
            }
            break;
        case 2:
            SetArcTarget(&g_rightArcElement, speaker);
            SetArcSpecialObject(&g_rightArcElement, partner);
            self->rightSpeaker = speaker;
            if (speaker) {
                self->waitFlags |= 4;
            }
            break;
        default:
            return;
        }
        break;
    // 3: a line: the speaker's portrait, its talking clip, the typed caption and the camera.
    case 3:
        if (self->leftSpeaker && MatchesObjectId(self->leftSpeaker, msg->speakerId)) {
            speaker = self->leftSpeaker;
            SetArcFade(&g_leftArcElement, 1);
            SetArcFade(&g_rightArcElement, 0);
        } else if (self->rightSpeaker && MatchesObjectId(self->rightSpeaker, msg->speakerId)) {
            speaker = self->rightSpeaker;
            SetArcFade(&g_rightArcElement, 1);
            SetArcFade(&g_leftArcElement, 0);
        } else {
            speaker = 0;
        }
        animId = msg->animationId;
        anim = 0;
        if (animId != -1) {
            anim = FindFirstObjectById(self->world, 2, animId, self);
            self->waitFlags |= 0x10;
        } else {
            if (speaker) {
                anim = FindFirstObjectById(self->world, 1, 0x54A, speaker);
            }
        }
        if (anim) {
            CreateAnimationPlayerWithoutPresetTargets((Animation*)anim, (BaseObject*)speaker, 0.0f, 1.0f, 1, &self->animationPlayer);
            AddAnimationPlayerRecordCallback(self->animationPlayer, (PlacedObject**)self);
        }
        caption = msg->text;
        if (caption && *caption) {
            g_typedTextCaptionBox.vt->setText(&g_typedTextCaptionBox, (const char*)caption);
            if (speaker) {
                *(Rgba4*)&g_typedTextCaptionBox.highlight = speaker->colorBytes;
            } else {
                g_typedTextCaptionBox.highlight = 0x80808080;
            }
            if (self->animationPlayer) {
                if (msg->animationId == -1) {
                    duration = msg->f8.f;
                } else {
                    duration = self->animationPlayer->anim->length;
                }
            } else {
                duration = msg->f8.f;
            }
            if (0.0f < duration) {
                CaptionBox* captionBox = &g_typedTextCaptionBox;
                captionBox->charsPerSecond = (f32)(GetStringLength((const char*)msg->text) + 10) / duration;
            } else {
                CaptionBox* captionBox = &g_typedTextCaptionBox;
                captionBox->charsPerSecond = 15.0f;
            }
            self->waitFlags |= 0x20;
        }
        if (msg->f4.f >= 0.0f) {
            SetTextPanelValuePercent(&g_typedTextCaptionBox, msg->f4.f + 1.0f);
            self->waitFlags |= 0x40;
        }
        if (msg->f8.f >= 0.0f) {
            self->waitFlags |= 0x80;
            self->waitDeadline = g_gameClock.time + msg->f8.f;
        }
        if (msg->subjectId != -1) {
            BaseObject* subject = FindFirstObjectById(self->world, 0x104, msg->subjectId, self->root ? self->root : self);
            SetTextPanelSubject(&g_typedTextCaptionBox, subject);
        }
        if (msg->anchorId != -1) {
            g_camera->targetController.anchorObject = FindFirstObjectByIdMode4(self->world, msg->anchorId, 0);
        } else if (self->cameraAnchorId != -1) {
            g_camera->targetController.anchorObject = FindFirstObjectByIdMode4(self->world, self->cameraAnchorId, 0);
        } else {
            g_camera->targetController.anchorObject = 0;
        }
        if (msg->waitsForKey) {
            self->waitFlags |= 0x100;
            self->waitKey = msg->waitKey;
        }
        self->waitFlags |= 8;
        break;
    case 4: {
        void* payload = &msg->f4;
        TriggerScriptEvent(self, 0x10, 1, &payload);
        break;
    }
    case 5:
        ShowCountedScreenElement(self->world);
        break;
    case 6:
        HideCountedScreenElement(self->world);
        break;
    case 7:
        QueueMovie(&g_moviePlayer, msg->f4.p);
        break;
    }
}

// Passes the notification on and forgets the animation player when kind 6 reports it gone.
void HandleStepSequenceNotification(StepSequence* self, s32 mode, void* value)
{
    HandlePlacedObjectNotification(self, mode, value);
    if (mode == 6 && value == self->animationPlayer)
        self->animationPlayer = 0;
}

// Tests what a step sequence is waiting for, as bits of waitFlags: 1 a voice still pending, 2 and 4
// the left and right speaker portraits shown (not waited for when the next step brings the other
// one), 8 the voice stream, 0x10 the clip, 0x20 the typed text, 0x40 the camera zoom, 0x80 the
// deadline, and 0x100 alone a button or stick move (its glyph shown meanwhile). Returns whether
// any condition is still unmet (non-zero), clearing the bits that are met.
s32 TestStepWaitConditions(StepSequence* self)
{
    s32 flags = self->waitFlags;
    if (flags & 2) {
        SequenceStep* nextStep = self->stepIndex < self->stepCount - 1 ? &((SequenceStep*)self->steps)[self->stepIndex + 1] : 0;
        if (nextStep != 0 && nextStep->type == 2) {
            if (flags == 2) return 0;
        }
        if (g_leftArcElement.target == self->leftSpeaker && g_leftArcElement.phase == 1) flags &= 0xFFFFFFFD;
    }
    if (flags & 4) {
        SequenceStep* nextStep = self->stepIndex < self->stepCount - 1 ? &((SequenceStep*)self->steps)[self->stepIndex + 1] : 0;
        if (nextStep != 0 && nextStep->type == 1 && flags == 4) return 0;
        if (g_rightArcElement.target == self->rightSpeaker && g_rightArcElement.phase == 1) flags &= 0xFFFFFFFB;
    }
    if (flags & 1) {
        if (CheckStreamVoicePending() == 0) flags &= 0xFFFFFFFE;
    }
    if (flags & 8) {
        if (HasStreamVoice() == 0) flags &= 0xFFFFFFF7;
    }
    if (flags & 0x10) {
        if (self->animationPlayer == 0) flags &= 0xFFFFFFEF;
    }
    if (flags & 0x20) {
        if (IsTextPanelTextTyped(&g_typedTextCaptionBox) != 0) flags &= 0xFFFFFFDF;
    }
    if (flags & 0x40) {
        if (g_camera->targetController.zoomFraction == g_typedTextCaptionBox.value) flags &= 0xFFFFFFBF;
    }
    if (flags & 0x80) {
        if (self->waitDeadline <= g_gameClock.time) flags &= 0xFFFFFF7F;
    }
    g_typedTextCaptionBox.buttonGlyph = 0;
    if (flags == 0x100) {
        s32 met;
        PadRecord* pad = (g_padRouting & 4) ? &g_padRecord : &g_blankPadRecord;
        s32 k = self->waitKey;
        met = 0;
        switch (k) {
        case 9:
            if (0.8f < pad->stickMagnitude) met = 1;
            break;
        case 10:
            if (0.8f < pad->secondStickMagnitude) met = 1;
            break;
        case 11:
            if (0.8f < __builtin_fabsf(pad->stickX)) met = 1;
            break;
        case 12:
            if (0.8f < __builtin_fabsf(pad->stickY)) met = 1;
            break;
        case 13:
            if (g_player != 0 && g_player->state == PLAYER_STATE_AIR) met = g_player->subState == PLAYER_SUBSTATE_DOUBLE_JUMP;
            break;
        case 14:
        {
            LevelRecord* fl = g_currentLevel;
            u32 keyBit = fl->bits & 4;
            met = keyBit != 0;
        }
            break;
        default:
            met = (pad->flags & g_stepWaitButtonMasks[k]) != 0;
            break;
        }
        if (met != 0) {
            flags = 0;
        } else {
            g_typedTextCaptionBox.buttonGlyph = g_stepWaitButtonGlyphs[k];
        }
    }
    self->waitFlags = flags;
    return flags != 0;
}

// Skips to the end of the sequence: runs the side effects of every remaining step that has one
// (script event 0x10 for type 4, showing or hiding the counted screen element for 5 and 6) without
// playing the captions.
void SkipRemainingSteps(StepSequence* self)
{
    if (self->state != 4) {
        if (self->stepIndex < self->stepCount) {
            for (self->stepIndex++; self->stepIndex < self->stepCount; self->stepIndex++) {
                SequenceStep* it = &((SequenceStep*)self->steps)[self->stepIndex];
                switch (it->type) {
                case 0: case 1: case 2: case 3: case 7:
                    break;
                case 4: {
                    s32* payload = &it->w4;
                    TriggerScriptEvent(self, 0x10, 1, &payload);
                    break;
                }
                case 5:
                    ShowCountedScreenElement(self->world);
                    break;
                case 6:
                    HideCountedScreenElement(self->world);
                    break;
                }
            }
        }
        if (self->mode == 2)
            PopStackElement(&g_elementStack);
    }
}

// Runs the sequence's steps in order: while the current step's wait condition is over, stops its
// animation player, advances and starts the next; past the last step the rest are skipped.
void RunStepSequence(StepSequence* self)
{
    s32 index;

    if (self->stepIndex < self->stepCount) {
        for (;;) {
            if (TestStepWaitConditions(self) != 0) {
                return;
            }
            if (self->animationPlayer != 0) {
                StopAnimationPlayer(self->animationPlayer);
                self->animationPlayer = 0;
            }
            index = self->stepIndex + 1;
            self->stepIndex = index;
            if (!(index < self->stepCount)) {
                break;
            }
            HandleStepSequenceMessage(self, (SequenceMessage*)((u8*)self->steps + index * 0x28));
        }
        SkipRemainingSteps(self);
    }
}

// Shows the text step: through the given host's method if there is one, else by pushing the
// typed-text caption box on the element stack.
void ShowStepSequenceText(StepSequence* sequence, SwitchedCollider* host)
{
    if (host != 0) {
        host->desc05()->receiveNode(host, sequence);
    } else {
        g_typedTextCaptionBox.child = sequence;
        PushStackElement(&g_elementStack, &g_typedTextCaptionBox);
    }
}

// Chooses the state a step sequence starts in when it is triggered: nothing happens when a caption
// is open, the timer is pressed, a voice is locked or it is the active sequence; otherwise state 1,
// or 5 when its target (or one of the extra targets) has been reached, or its current state in mode
// 2.
void ChooseStepSequenceState(StepSequence* self)
{
    SprintCaption* timer = &g_timerCaption;
    if (timer->state >= 2 || timer->pressed != 0)
        return;
    if (IsStreamVoiceLocked() != 0)
        return;
    if (g_screenFadeMode == SCREEN_FADE_MODE_FADING_OUT)
        return;
    if (self == g_activeStepSequence)
        return;
    s32 mode = 1;
    if (*(s32*)self->playedSlot != 0) {
        mode = (self->mode == 2) ? self->state : 5;
    } else {
        s32 n = self->extraTargetCount;
        if (n > 0) {
            for (s32 i = 0; i < n; i++) {
                if (*(s32*)self->extraTargets[i] != 0) {
                    mode = 5;
                    break;
                }
            }
        }
    }
    SetStepSequenceState(self, mode);
}

// Sets the sequence's state to 0 unless it is in state 1 or 3.
void ResetStepSequence(StepSequence* self)
{
    if (self->state != 1 && self->state != 3) {
        SetStepSequenceState(self, 0);
    }
}

// Looks up the level entry for key and its indexed target slot of kind, and appends it to the
// sequence's list of extra targets (at most 4).
void AddSequenceExtraTarget(StepSequence* self, s32 key, u32 kind)
{
    if ((u32)self->extraTargetCount >= 4) return;
    void* level = GetLevelRecord(key);
    if (!level) return;
    void* slot = GetIndexedTargetSlot(level, kind);
    if (!slot) return;
    u32 count = self->extraTargetCount;
    self->extraTargets[count] = slot;
    self->extraTargetCount = count + 1;
}

// The game's single assist controller.
void* GetAssistController(void)
{
    return &g_assistController;
}

// Zeroes the controller's 0x24 bytes.
void ClearAssistController(void* controller)
{
    FillMemory(controller, 0, 0x24);
}

// Resets the assist controller for a new level: the coin ranges to their defaults, the tuning by
// the level (no carry-over in the prologue, the last episode and the hubs, none once the treasure
// key is found, else the normal one), the assist level clamped to it, and the countdowns to the
// next bonus drop (by the assist level) and the next extra life (by the extra-life meter).
void ResetAssistForLevel(AssistController* self)
{
    self->bonusCoinsMin = 4;
    self->bonusCoinsMax = 6;
    self->coinsMin = 1;
    self->coinsMax = 3;
    GameProgress* progress = g_saveData;
    // The tuning table for this level.
    if (progress->episodeIndex == 0 || progress->episodeIndex == 5 || progress->levelIndex == 1) self->table = &g_assistTuningNoCarryOver;
    else if (!(g_currentLevel->flags & 2)) self->table = g_assistTuningNormal;
    else self->table = &g_assistTuningKeyFound;
    SetAssistLevel(self, g_currentLevel->assistLevel);
    // Drops until the next coin bonus: a random count between bounds that move with the assist
    // level.
    s32 minAtZero = ((AssistTuning*)self->table)->bonusIntervalMinAtZero;
    s32 minAtFull = ((AssistTuning*)self->table)->bonusIntervalMinAtFull;
    f32 level = g_currentLevel->assistLevel;
    s32 intervalMin;
    if (minAtZero == minAtFull) intervalMin = minAtFull;
    else if (minAtZero < minAtFull) intervalMin = minAtZero + (s32)(level * ((f32)minAtFull + 0.99900001f - (f32)minAtZero));
    else intervalMin = minAtFull + (s32)((1.0f - level) * ((f32)minAtZero + 0.99900001f - (f32)minAtFull));
    s32 maxAtZero = ((AssistTuning*)self->table)->bonusIntervalMaxAtZero;
    s32 maxAtFull = ((AssistTuning*)self->table)->bonusIntervalMaxAtFull;
    level = g_currentLevel->assistLevel;
    s32 intervalMax;
    if (maxAtZero == maxAtFull) intervalMax = maxAtFull;
    else if (maxAtZero < maxAtFull) intervalMax = maxAtZero + (s32)(level * ((f32)maxAtFull + 0.99900001f - (f32)maxAtZero));
    else intervalMax = maxAtFull + (s32)((1.0f - level) * ((f32)maxAtZero + 0.99900001f - (f32)maxAtFull));
    s32 drops = RandomIntInRange(intervalMin, intervalMax);
    s32 i = 0;
    ThresholdRange* interval = 0;
    self->dropsUntilBonus = drops;
    // Drops until the next extra life: from the first interval the extra-life meter reaches.
    for (; i < ((AssistTuning*)self->table)->lifeIntervalCount; i++) {
        interval = &((AssistTuning*)self->table)->lifeIntervals[i];
        if (interval->threshold <= g_currentLevel->extraLifeMeter) break;
    }
    self->dropsUntilLife = RandomIntInRange(interval->low, interval->high);
    self->mercyCharmsGiven = 0;
}

// On entering a level: when it is the level just played being reloaded (bit 8 of the load
// request's flags, g_worldLoadFlags), gives Sly the lucky charms his assist level has earned (one from
// mercyCharmLevel1, two from mercyCharmLevel2); on a fresh entry clamps the assist level to the
// tuning's entry range. Then RemoveLuckyCharmPickups.
void ApplyLevelEntryAssist(AssistController* self)
{
    if (g_worldLoadFlags & WORLD_LOAD_FLAG_SAME_LEVEL) {
                if (((AssistTuning*)self->table)->mercyCharmLevel1 <= g_currentLevel->assistLevel && g_currentLevel->assistLevel < ((AssistTuning*)self->table)->mercyCharmLevel2) {
            if (g_saveData->luckyCharms < ((AssistTuning*)self->table)->mercyCharms1) {
                SetLuckyCharms(((AssistTuning*)self->table)->mercyCharms1);
                self->mercyCharmsGiven = 1;
            }
        } else if (((AssistTuning*)self->table)->mercyCharmLevel2 <= g_currentLevel->assistLevel) {
            if (g_saveData->luckyCharms < ((AssistTuning*)self->table)->mercyCharms2) {
                SetLuckyCharms(((AssistTuning*)self->table)->mercyCharms2);
                self->mercyCharmsGiven = 1;
            }
        }
    } else {
        f32 level = ClampToRange((ValueRange*)((u8*)((AssistTuning*)self->table)->entryLevelRange), g_currentLevel->assistLevel);
        SetAssistLevel(self, level);
    }
    RemoveLuckyCharmPickups(g_currentWorld);
}

// An empty load notification of the assist controller.
void NotifyAssistControllerLoaded(void* self)
{
}

// A failure (a life lost, a race or minigame lost; amount 1 or less for a minigame done in part):
// raises the assist level by amount times the tuning's failure step, and the extra-life meter by
// amount times a step that grows with few lives left or after a game over, clamped to 0..1.
void RaiseAssistForFailure(AssistController* self, f32 amount)
{
    f32 level = g_currentLevel->assistLevel + amount * ((AssistTuning*)self->table)->failureStep;
    SetAssistLevel(self, level);
    s32 index = g_saveData->lives;
    f32 lifeStep;
    if (index < 0) {
        lifeStep = ((AssistTuning*)self->table)->lifeMeterStepGameOver;
    } else {
        lifeStep = ((AssistTuning*)self->table)->lifeMeterStep;
        if (index <= ((AssistTuning*)self->table)->lowLives) {
            lifeStep += ((AssistTuning*)self->table)->lifeMeterStepLowLives;
        }
    }
    f32 result = ((f32 (*)(void*, f32))ClampToRange)(&g_unitRange, g_currentLevel->extraLifeMeter + amount * lifeStep);
    g_currentLevel->extraLifeMeter = result;
}

// Progress (a checkpoint, or a boss phase hit): lowers the assist level by the tuning's step for a
// checkpoint reached for the first time (none for one reached before), then marks it.
void LowerAssistForProgress(AssistController* self, FlaggedObject* node)
{
    f32 value;
    if (node != 0) {
        s32 idx = node->ordinal;
        s32 bit = 1 << (idx & 7);
        if (g_currentLevel->progressMarks[idx / 8] & bit) {
            value = ((AssistTuning*)self->table)->repeatProgressStep;
            goto have;
        }
    }
    value = ((AssistTuning*)self->table)->newProgressStep;
have:
    SetAssistLevel(self, g_currentLevel->assistLevel + value);
    if (node != 0) {
        LevelRecord* level = g_currentLevel;
        s32 idx = node->ordinal;
        s32 bit = 1 << (idx & 7);
        u8 cur = level->progressMarks[idx / 8];
        if (cur & bit) return;
        level->progressMarks[idx / 8] = cur | bit;
        level->progressMarkCount = level->progressMarkCount + 1;
    }
}

// Success (the treasure key, a race or a pair job won): the assist level and the extra-life meter
// back to 0, and the progress marks cleared.
void ResetAssist(AssistController* self)
{
    SetAssistLevel(self, 0.0f);
    LevelRecord* level = g_currentLevel;
    level->extraLifeMeter = 0.0f;
    level->progressMarkCount = 0;
    FillMemory(level->progressMarks, 0, 1);
}

// What a defeated guard or a broken object drops at a point (while the world's coins are enabled):
// n coins for n above 0, nothing for 0, and for COIN_DROP_ASSISTED an extra life when its
// countdown has run out and the extra-life meter allows (which costs the meter), else a bonus of
// 4 to 6 coins when its countdown has run out, else 1 to 3. Unless keepCountdowns is set the drop
// counts down both countdowns and wears the meter down a little.
void DropRewardPickups(AssistController* self, void* point, s32 n, s32 keepCountdowns)
{
    s32 did = 0;
    if ((g_currentWorld)->coinsEnabled != 0 && n != 0) {
        if (!keepCountdowns) {
            self->dropsUntilLife--;
            self->dropsUntilBonus--;
        }
        if (n > 0) {
            ScatterPickups(g_currentWorld, PICKUP_CLASS_COIN, (Vec4*)point, n, 0);
        } else {
            // An extra life is due: spend the meter on it and draw the next countdown.
            if (self->dropsUntilLife < 0) {
                if (g_currentLevel->extraLifeMeter != 0.0f) {
                    did = 1;
                    g_currentLevel->extraLifeMeter = ClampToRange(&g_unitRange, g_currentLevel->extraLifeMeter + ((AssistTuning*)self->table)->lifeMeterCostPerLife);
                }
                s32 i = 0;
                ThresholdRange* interval = 0;
                while (i < ((AssistTuning*)self->table)->lifeIntervalCount) {
                    interval = &((AssistTuning*)self->table)->lifeIntervals[i];
                    if (g_currentLevel->extraLifeMeter >= interval->threshold) break;
                    i++;
                }
                self->dropsUntilLife = RandomIntInRange(interval->low, interval->high);
            }
            // A fuller meter shortens the countdown to the next life.
            if (!keepCountdowns) {
                for (s32 i = 0; i < ((AssistTuning*)self->table)->lifeIntervalCount - 1; i++) {
                    if (((AssistTuning*)self->table)->lifeIntervals[i].threshold <= g_currentLevel->extraLifeMeter) {
                        s32 drops = RandomIntInRange(((AssistTuning*)self->table)->lifeIntervals[i].low, ((AssistTuning*)self->table)->lifeIntervals[i].high);
                        self->dropsUntilLife = (self->dropsUntilLife < drops) ? self->dropsUntilLife : drops;
                        goto done;
                    }
                }
            done:;
            }
            // Drop the life, else the bonus coins (and draw the next bonus countdown), else a
            // few coins.
            if (did) {
                ScatterPickups(g_currentWorld, PICKUP_CLASS_EXTRA_LIFE, (Vec4*)point, 1, 0);
            } else {
                s32 minCoins, maxCoins;
                if (self->dropsUntilBonus < 0) {
                    minCoins = self->bonusCoinsMin;
                    maxCoins = self->bonusCoinsMax;
                    self->dropsUntilBonus = RandomIntInRange(AssistLerp::Get(((AssistTuning*)self->table)->bonusIntervalMinAtZero, ((AssistTuning*)self->table)->bonusIntervalMinAtFull), AssistLerp::Get(((AssistTuning*)self->table)->bonusIntervalMaxAtZero, ((AssistTuning*)self->table)->bonusIntervalMaxAtFull));
                } else {
                    minCoins = self->coinsMin;
                    maxCoins = self->coinsMax;
                }
                n = RandomIntInRange(minCoins, maxCoins);
                if (n) ScatterPickups(g_currentWorld, PICKUP_CLASS_COIN, (Vec4*)point, n, 0);
            }
        }
    }
    if (!keepCountdowns) {
        g_currentLevel->extraLifeMeter = ClampToRange(&g_unitRange, g_currentLevel->extraLifeMeter + ((AssistTuning*)self->table)->lifeMeterDecayPerDrop);
    }
}

// Stores the assist level, clamped to the tuning's bounds.
void SetAssistLevel(AssistController* self, f32 level)
{
    f32 value = ClampToRange((ValueRange*)self->table, level);
    g_currentLevel->assistLevel = value;
}

// Sets where in an item the list's links sit.
void SetListLinkOffset(ObjectList* self, s32 offset)
{
    self->offset = offset;
}

// Empties the list (head and tail cleared).
void ClearList(ObjectList* self)
{
    self->tail = 0;
    self->head = 0;
}

// Clears an item's next and previous links.
void ClearListLinks(ListLink* links)
{
    links->prev = 0;
    links->next = 0;
}

// An item's links in the list.
ListLink* GetListLinks(ObjectList* list, void* item)
{
    return (ListLink*)((u8*)item + list->offset);
}

// Puts item at the tail of the list.
void AppendToList(ObjectList* self, void* item)
{
    ListLink* slot = GetListLinks(self, item);
    if (self->tail == 0) {
        self->head = item;
    } else {
        ListLink* oldTail = GetListLinks(self, self->tail);
        slot->prev = self->tail;
        oldTail->next = item;
    }
    self->tail = item;
}

// Puts item at the head of the list.
void PrependToList(ObjectList* self, void* item)
{
    ListLink* slot = GetListLinks(self, item);
    if (self->head == 0) {
        self->tail = item;
        self->head = item;
        return;
    }
    {
        ListLink* oldHead = GetListLinks(self, self->head);
        slot->next = self->head;
        oldHead->prev = item;
        self->head = item;
    }
}

// Inserts item into the list just before the item before; a null before appends, the head prepends.
void InsertBeforeInList(ObjectList* self, void* before, void* item)
{
    if (before == 0) {
        AppendToList(self, item);
        return;
    }
    if (before == self->head) {
        PrependToList(self, item);
        return;
    }
    ListLink* next = GetListLinks(self, item);
    ListLink* previous = GetListLinks(self, before);
    void* after = previous->prev;
    ListLink* afterSlot = GetListLinks(self, after);
    next->next = before;
    next->prev = after;
    previous->prev = item;
    afterSlot->next = item;
}

LINKER_REMNANT(func_001525F8);

// Unlinks item from the intrusive list. Any live list walk (ListFrame) that stands on it is first
// stepped back to the previous item, so the walk can go on safely; the item's links are cleared.
void RemoveFromList(ObjectList* list, void* item)
{
    ListLink* link = GetListLinks(list, item);
    ListFrame* frame = g_activeListFrames;
    while (frame != 0) {
        if (frame->link != (u8*)link) {
            frame = frame->prev;
            continue;
        }
        if (link->prev != 0) frame->link = (u8*)GetListLinks(list, link->prev);
        else frame->link = (u8*)list;
        frame = frame->prev;
    }
    if (link->prev != 0) {
        GetListLinks(list, link->prev)->next = link->next;
    } else {
        list->head = link->next;
    }
    if (link->next != 0) {
        GetListLinks(list, link->next)->prev = link->prev;
    } else {
        list->tail = link->prev;
    }
    link->next = 0;
    link->prev = 0;
}

// True when item is linked in the list: it has a next link or is the tail.
s32 IsInList(ObjectList* self, void* item)
{
    ListLink* slot = GetListLinks(self, item);
    s32 result = 0;
    if (slot->next != 0) {
        goto matched;
    }
    if (self->tail != item) {
        goto done;
    }
matched:
    result = 1;
done:
    return result;
}

// Whether the list has no items.
s32 IsListEmpty(ObjectList* self)
{
    return self->head == 0;
}

// Moves every item of src onto the end of dst and empties src.
void SpliceListToEnd(ObjectList* dst, ObjectList* src)
{
    if (src->head != 0) {
        if (dst->head == 0) {
            *dst = *src;
            ClearList(src);
        } else {
            ListLink* dstTail = GetListLinks(dst, dst->tail);
            ListLink* srcHead = GetListLinks(src, src->head);
            dstTail->next = src->head;
            srcHead->prev = dst->tail;
            dst->tail = src->tail;
            ClearList(src);
        }
    }
}

// Counts the items by walking the list's next links.
s32 CountListItems(ObjectList* list)
{
    s32 count = 0;
    u8* node = (u8*)list->head;
    if (node != 0) {
        s32 stride = list->offset;
        do {
            node = *(u8**)(node + stride);
            count++;
        } while (node != 0);
    }
    return count;
}

// Resets the DMA controller and GS paths and keeps the channel records of VIF0, VIF1, GIF, from-SPR
// and to-SPR (channels 0, 1, 2, 8 and 9).
void InitDmaChannels()
{
    ResetDmaController(1);
    ResetGsPaths();
    g_vif0Channel = GetDmaChannel(0);
    g_vif1Channel = GetDmaChannel(1);
    g_gifChannel = GetDmaChannel(2);
    g_fromSprChannel = GetDmaChannel(8);
    g_toSprChannel = GetDmaChannel(9);
}

extern const VtableEntry g_packetWriterVtable[4] = {{0, 0}, {0, SkipDisplayListWriterSlot}, {0, 0}, {0, 0}};

// Clears the buffer and installs the packet writer's method table.
PacketWriter* InitPacketBuffer(PacketWriter* self)
{
    self->padsOnClose = 0;
    self->closesThroughTable = 0;
    self->vt = (const PacketWriterVt*)g_packetWriterVtable;
    ClearPacketBuffer(self);
    return self;
}

// Forgets the buffer's memory: begin, cursor, end and open tag are zeroed.
void ClearPacketBuffer(PacketWriter* self)
{
    self->end = 0;
    self->begin = 0;
    self->openHeader = 0;
    self->cur = 0;
}

// Moves the cursor back to the start and forgets the open tag.
void RewindPacketBuffer(PacketWriter* self)
{
    u8* begin = self->begin;
    self->openHeader = 0;
    self->cur = begin;
}

// Reserves count quadwords of permanent memory for the buffer.
void AllocatePacketBuffer(PacketWriter* self, s32 count)
{
    s32 size = count << 4;
    u8* base = (u8*)ReservePermanentMemory(size);
    self->cur = base;
    self->end = base + size;
    self->begin = base;
}

// Takes count quadwords from front memory for the buffer.
void AllocateQuadwordBuffer(PacketWriter* buffer, u32 count, u32 kind)
{
    u32 bytes = count << 4;
    u8* memory = (u8*)AllocateFrontMemory(bytes);
    buffer->cur = memory;
    buffer->end = memory + bytes;
    buffer->begin = memory;
}

// Takes count quadwords from back (temporary) memory for the buffer.
void AllocateTempPacketBuffer(PacketWriter* buffer, u32 count)
{
    u32 bytes = count << 4;
    u8* memory = (u8*)AllocateBackMemory(bytes);
    buffer->cur = memory;
    buffer->end = memory + bytes;
    buffer->begin = memory;
}

// Points the buffer at count quadwords of caller-provided memory.
void UsePacketBufferMemory(PacketWriter* self, s32 count, void* memory)
{
    u8* base = (u8*)memory;
    self->begin = base;
    self->cur = base;
    self->end = base + count * 16;
}

// Closes the buffer's tag, gives its quadword count and start address, and clears the buffer
// without freeing it.
void DetachPacketBuffer(PacketWriter* self, u32* outCount, u8** outBegin)
{
    CloseDmaTag(self);
    if (outCount != 0) {
        *outCount = ((u32)self->cur - (u32)self->begin) >> 4;
    }
    if (outBegin != 0) {
        *outBegin = self->begin;
    }
    ClearPacketBuffer(self);
}

// Closes the buffer's tag and gives its quadword count and start; with copy non-null a copy of the
// data in front memory. The buffer is then cleared.
void DetachPacketBufferCopy(PacketWriter* self, s32* count, u8** begin, void** copy, s32 flags)
{
    CloseDmaTag(self);
    u32 n = (self->curU - (u32)self->begin) >> 4;
    if (count != 0) {
        *count = n;
    }
    if (begin != 0) {
        *begin = self->begin;
    }
    if (copy != 0) {
        *copy = CopyToFrontMemory(n << 4, self->begin);
    }
    ClearPacketBuffer(self);
}

// Closes the buffer's tag, flushes the data cache, starts the DMA chain from the buffer's start on
// the given channel and rewinds the cursor.
void SubmitPacketBuffer(PacketWriter* self, DmaChannel* dma)
{
    CloseDmaTag(self);
    SyncDataCache(0);
    StartDmaChain(dma, self->begin);
    self->cur = self->begin;
}

LINKER_REMNANT(func_00152B30);

// Closes any open tag and opens a new count tag at the cursor; CloseDmaTag fills in its size
// later.
void BeginDmaTag(PacketWriter* self)
{
    CloseDmaTag(self);
    u8* tag = self->cur;
    self->openHeader = (s32*)tag;
    self->cur = tag + 16;
    *(u64*)tag = 0x10000000;
    *(u64*)((u8*)self->openHeader + 8) = 0;
}

// Appends a DMA ref tag (id 4) with the given address and size halves. If a tag was open it is
// closed first and a fresh count tag is opened after it.
void AddDmaRefTag(PacketWriter* self, s32 qwc, void* address)
{
    s32 flag = 0;
    if (self->openHeader != 0) {
        CloseDmaTag(self);
        flag = 1;
    }
    u8* tag = self->cur;
    self->cur = tag + 16;
    *(u64*)tag = (u64)qwc | 0x40000000 | ((u64)(u32)address << 32);
    // DMA tag record in the packet buffer, not an object
    *(u64*)(tag + 8) = 0;
    if (flag != 0) {
        u8* countTag = self->cur;
        self->openHeader = (s32*)countTag;
        self->cur = countTag + 16;
        *(u64*)countTag = 0x10000000;
        // DMA tag record in the packet buffer, not an object
        *(u64*)((u8*)self->openHeader + 8) = 0;
    }
}

// Appends a DMA call tag (id 5) with the given address; an open tag is closed first and reopened
// after it.
void AddDmaCallTag(PacketWriter* self, void* address)
{
    s32 flag = 0;
    if (self->openHeader != 0) {
        CloseDmaTag(self);
        flag = 1;
    }
    u8* tag = self->cur;
    self->cur = tag + 16;
    *(u64*)tag = ((u64)(u32)address << 32) | 0x50000000;
    // DMA tag record in the packet buffer, not an object
    *(u64*)(tag + 8) = 0;
    if (flag != 0) {
        u8* countTag = self->cur;
        self->openHeader = (s32*)countTag;
        self->cur = countTag + 16;
        *(u64*)countTag = 0x10000000;
        // DMA tag record in the packet buffer, not an object
        *(u64*)((u8*)self->openHeader + 8) = 0;
    }
}

// Closes the open tag and appends a DMA return tag (id 6).
void AddDmaReturnTag(PacketWriter* self)
{
    CloseDmaTag(self);
    u64* tag = (u64*)self->cur;
    // packet buffer: the cursor steps over the 16-byte tag, not an object field
    self->cur = (u8*)tag + 0x10;
    tag[0] = 0x60000000ull;
    tag[1] = 0;
}

// Copies n quadwords from src at the write cursor and advances it.
void AppendPacketQuadwords(PacketWriter* self, s32 n, void* src)
{
    CopyQuadwords(self->cur, src, n);
    self->cur += n * 16;
}

// Closes the open tag and appends a DMA end tag (id 7).
void AddDmaEndTag(PacketWriter* self)
{
    CloseDmaTag(self);
    u8* cursor = self->cur;
    self->cur = cursor + 0x10;
    *(u64*)cursor = 0x70000000;
    // DMA tag record in the packet buffer, not an object
    *(u64*)(cursor + 8) = 0;
}

// Ends the open DMA tag: pads the write cursor to 16 bytes, then stores the tag's quadword count in
// its low bits and clears it. A writer with a close method of its own calls that instead.
void CloseDmaTag(PacketWriter* self)
{
    if (self->padsOnClose != 0) {
        s32 cursor = self->curS;
        if ((cursor & 0xF) != 0) {
            *(s32*)cursor = 0;
            cursor += 4;
            while ((cursor & 0xF) != 0) { *(s32*)cursor = 0; cursor += 4; }
        }
        self->curS = cursor;
    } else if (self->closesThroughTable != 0) {
        const PacketWriterVt* vt = self->vt;
        vt->close((PacketWriter*)((u8*)self + vt->adj1), 0);
    }
    s32* header = self->openHeader;
    if (header != 0) {
        *header = *header | (((self->curS - (s32)header) >> 4) - 1);
        self->openHeader = 0;
    }
}

// An empty method.
void SkipDisplayListWriterSlot() {}

LINKER_REMNANT(func_00152E20);

// A texture render object's initialiser: a placed object's.
void InitTextureRenderObject(TextureRenderObject* self)
{
    InitPlacedObject(self);
}

// Builds, for a texture render object, the two DMA packets that draw into the range record's
// texture: the first clears the texture's area and sets the frame, the second draws the sprites
// that render into it (GIF register writes, tags and vertices for a texture of tex->w by tex->h).
// They are kept in the object and sent when it renders.
void BuildTexturePackets(TextureRenderObject* self, RangeRecord* range)
{
    PacketWriter gifWriter;
    PacketWriter vifWriter;
    Vec4U innerCorner;
    Vec4U outerCorner;
    Quad4 gifTag;
    TextureHeader* tex;
    s32 i;
    u64 bits;
    s32 right;
    s32 bottom;
    s32 rightHalf;
    s32 bottomHalf;

    self->drawRange = range;
    if (range == 0) {
        return;
    }
    tex = (TextureHeader*)*range->link->elems->entries;
    // First packet: clear the texture to black, then two corner vectors for the VU code
    // [inference: its clip bounds].
    InitGifPacket(&gifWriter);
    InitPacketWriter(&vifWriter);
    PushBackMemoryMark();
    AllocateTempPacketBuffer(&gifWriter, 0x40);
    AllocateTempPacketBuffer(&vifWriter, 0x40);
    WriteVifFlushE(&vifWriter);
    SetupTextureRenderTarget(tex, &gifWriter);
    BeginGifTag(&gifWriter, 0x246, 3, 0x551);
    AddGifRgbaEntry(&gifWriter, 0);
    AddGifXyzEntry(&gifWriter, 0, 0, 0);
    AddGifXyzEntry(&gifWriter, tex->w << 4, tex->h << 4, 0);
    BeginGifTag(&gifWriter, 0x200, 1, 0xE);
    AddGifRegisterWrite(&gifWriter, 0x41, ((u64)(tex->w - 2) << 16) | (((u64)(tex->h - 2) << 48) | 0x100000001ULL));
    EndGifPacket(&gifWriter);
    WriteVifDirectFromWriter(&vifWriter, &gifWriter);
    innerCorner.x = (f32)((tex->w - 1) * 8) * 1024.0f;
    innerCorner.y = (f32)((tex->h - 1) * 8) * 1024.0f;
    innerCorner.z = 0;
    outerCorner.x = (f32)(tex->w * 8) * 1024.0f + 8589934592.0f;
    outerCorner.y = (f32)(tex->h * 8) * 1024.0f + 8589934592.0f;
    outerCorner.z = 0;
    WriteVifBaseOffset(&vifWriter, 0, 0);
    CopyWordsToWriter(&vifWriter, 8, 1, (u32*)&innerCorner, 0);
    CopyWordsToWriter(&vifWriter, 8, 1, (u32*)&outerCorner, 1);
    ClearPacketBuffer(&gifWriter);
    UsePacketBufferMemory(&gifWriter, 1, &gifTag);
    ReserveGifPackedData(&gifWriter, 0x24D, 0, 3, 0x412, 0);
    CopyWordsToWriter(&vifWriter, 0xC, 1, (u32*)&gifTag, 0xC);
    DetachPacketBufferCopy(&vifWriter, &self->firstPacketQwc, 0, &self->firstPacket, 0x13);
    PopBackMemoryMark();
    // Second packet: draw the texture over itself three times per pass, shifted by half and
    // whole texels, two passes [inference: a soften].
    PushBackMemoryMark();
    ClearPacketBuffer(&gifWriter);
    ClearPacketBuffer(&vifWriter);
    AllocateTempPacketBuffer(&gifWriter, 0x80);
    AllocateTempPacketBuffer(&vifWriter, 0x80);
    bits = (tex->tex0 & ~0x1800000000ULL) | 0x800000000ULL;
    BeginGifTag(&gifWriter, 0x200, 1, 0xE);
    AddGifRegisterWrite(&gifWriter, 0x3F, 0);
    AddGifRegisterWrite(&gifWriter, 7, bits);
    AddGifRegisterWrite(&gifWriter, 0x15, 0x61);
    AddGifRegisterWrite(&gifWriter, 0x48, 0x31001);
    BeginGifTag(&gifWriter, 0x316, 5, 0xE5353);
    right = tex->w << 4;
    bottom = tex->h << 4;
    rightHalf = right + 8;
    bottomHalf = bottom + 8;
    for (i = 1; i >= 0; i--) {
        AddGifUvEntry(&gifWriter, 0x10, 8);
        AddGifXyzEntry(&gifWriter, 0, 0, 0);
        AddGifUvEntry(&gifWriter, right + 0x10, bottomHalf);
        AddGifXyzEntry(&gifWriter, right, bottom, 0);
        AddGifRegisterWrite(&gifWriter, 0x3F, 0);
        AddGifUvEntry(&gifWriter, 8, 0x10);
        AddGifXyzEntry(&gifWriter, 0, 0, 0);
        AddGifUvEntry(&gifWriter, rightHalf, bottom + 0x10);
        AddGifXyzEntry(&gifWriter, right, bottom, 0);
        AddGifRegisterWrite(&gifWriter, 0x3F, 0);
        AddGifUvEntry(&gifWriter, 8, 8);
        AddGifXyzEntry(&gifWriter, 8, 8, 0);
        AddGifUvEntry(&gifWriter, rightHalf, bottomHalf);
        AddGifXyzEntry(&gifWriter, rightHalf, bottomHalf, 0);
        AddGifRegisterWrite(&gifWriter, 0x3F, 0);
    }
    EndGifPacket(&gifWriter);
    WriteVifFlush(&vifWriter);
    WriteVifDirectFromWriter(&vifWriter, &gifWriter);
    DetachPacketBufferCopy(&vifWriter, &self->secondPacketQwc, 0, &self->secondPacket, 0x13);
    PopBackMemoryMark();
}

// If the object has a draw range, runs its slot-27 method and queues a deferred request that draws
// its parts with a transform built from the given matrix.
void QueuePlacedObjectDraw(TextureRenderObject* self, void* unused, void* quads)
{
    (void)unused;
    if (self->drawRange != 0) {
        self->desc02()->updateAttachmentFrames(self, quads);
        DeferredRequest request;
        (void)FillMemory(&request, 0, 0x80);
        request.callback = (void*)DrawPlacedObjectParts;
        request.group = 0;
        BuildPlacedObjectTransform(self, (Quad16*)quads, (ScaledTransform*)&request.block);
        request.arg = self;
        QueueDeferredRequest(&request);
    }
}

// The file's .data, 0x261CC8 to 0x261F28, in retail's order: the globals its functions read
// (g_assistController and the DMA channel words are read by many files, which keep them extern).
ObjectLink g_pooledObjectLinks[1] = { { 2, 0x2BC, 0x574 } };
f32 g_launchHorizontalSpeed = 500.0f;
f32 g_launchLiftSpeed = 800.0f;
ObjectLink g_takerLinks[3] = { { 4, 0x2B4, 0x734 }, { 4, 0x2B5, 0x738 }, { 0, 0x2B6, 0x73C } };
u16 g_stepWaitButtonMasks[16] = {0x40,0x40,0x80,0x20,0x10,4,1,8,2,0,0,0,0,0,0,0};
u8 g_stepWaitButtonGlyphs[16] = {0x58,0x58,0x53,0x4F,0x54,0x4C,0x6C,0x52,0x72,0x28,0x29,0x28,0x28,0x58,0,0};
// size: s32 counter (lw/sw), 4 bytes before an 8-aligned next label
s32 g_controlBlockingElementCount = 0;
ThresholdRange g_extraLifeIntervals[4] = {
    { 0.8f, 2, 5 }, { 0.4f, 6, 10 }, { 0.2f, 15, 25 }, { 0.0f, 50, 100 }
};
AssistTuning g_assistTuningNormal[2] = {
    { 0, 1.0f, 0.0f, 0.6f, 0.1f, -0.8f, 0.0f, 4, 6, 0, 2, 0.399f, 1, 0.799f, 2, 0.075f, 0.25f, -0.2f, -0.003f, 2, 0.075f, 4, g_extraLifeIntervals, 0 },
    { 0, 0.5f, 0.0f, 0.2f, 0.1f, -0.4f, -0.4f, 4, 6, 0, 2, 0.399f, 0, 0.799f, 0, 0.075f, 0.25f, -0.2f, -0.003f, 2, 0.075f, 4, g_extraLifeIntervals, 0 },
};
AssistTuning g_assistTuningKeyFound = { 0, 0.0f, 0.0f, 0.2f, 0.0f, 0.0f, 0.0f, 4, 6, 0, 2, 0.399f, 0, 0.799f, 0, 0.075f, 0.25f, -0.2f, -0.003f, 2, 0.075f, 4, g_extraLifeIntervals, 0 };
AssistTuning g_assistTuningNoCarryOver = { 0, 1.0f, 0.0f, 0.0f, 0.1f, -0.8f, 0.0f, 4, 6, 0, 2, 0.399f, 1, 0.799f, 2, 0.075f, 0.25f, -0.2f, -0.003f, 2, 0.075f, 4, g_extraLifeIntervals, 0 };
// size: ClearAssistController clears 0x24 bytes of it
AssistController g_assistController = {};
// size: semaphore id from GetDmaChannel (lw/sw), 4-byte label
DmaChannel* g_vif0Channel = 0;
DmaChannel* g_vif1Channel = 0;
DmaChannel* g_gifChannel = 0;
DmaChannel* g_fromSprChannel = 0;
// The file's last .data: the 8 zero bytes after it are the linker's padding before
// active_set_solver.cpp's 16-aligned .data (g_unitSquareToClipMatrix).
DmaChannel* g_toSprChannel = 0;
